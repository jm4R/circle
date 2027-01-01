#include <circle/window.hpp>

#include <circle/application.hpp>
#include <circle/diagnostics.hpp>
#include <circle/file_dialog.hpp>
#include <circle/sdl_input_adapter.hpp>

#include "private/drag_session.hpp"
#include "private/gfx.hpp"
#include "private/web_accessibility.hpp"
#include "private/web_text_input.hpp"
#include "private/window_services.hpp"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace circle {
namespace {

struct window_flag_mapping
{
    window_flags flag;
    SDL_WindowFlags native_flag;
    bool inverted;
    bool setter_inverted;
    decltype(&SDL_SetWindowBordered) set;
};

constexpr window_flag_mapping window_flag_mappings[]{
    {window_flags::frameless_window_hint, SDL_WINDOW_BORDERLESS, false, true,
     SDL_SetWindowBordered},
    {window_flags::window_stays_on_top_hint, SDL_WINDOW_ALWAYS_ON_TOP, false,
     false, SDL_SetWindowAlwaysOnTop},
    {window_flags::window_does_not_accept_focus, SDL_WINDOW_NOT_FOCUSABLE,
     false, true, SDL_SetWindowFocusable},
    {window_flags::fixed_size, SDL_WINDOW_RESIZABLE, true, false,
     SDL_SetWindowResizable},
};

SDL_WindowFlags native_window_flags(window_flags requested)
{
    SDL_WindowFlags result{};
    for (const auto& mapping : window_flag_mappings)
    {
        const bool enabled = (requested & mapping.flag) == mapping.flag;
        if (enabled != mapping.inverted)
        {
            result |= mapping.native_flag;
        }
    }
    return result;
}

window_flags effective_window_flags(SDL_Window* native)
{
    const auto state = SDL_GetWindowFlags(native);
    auto result = window_flags::window;
    for (const auto& mapping : window_flag_mappings)
    {
        const bool enabled = (state & mapping.native_flag) != 0;
        if (enabled != mapping.inverted)
        {
            result = result | mapping.flag;
        }
    }
    return result;
}

} // namespace

bool window::start_system_move()
{
    runtime_service().require_owner_thread();
    if (!detail::start_system_move(ctx_->window))
    {
        return false;
    }
    cancel_pointer_sequence();
    return true;
}

class window::sdl_target final : public render_target
{
public:
    explicit sdl_target(window& owner) : owner_{owner} {}

protected:
    bool begin_frame(gfx::context& ctx) override
    {
        auto& native = *owner_.ctx_;
        if (std::exchange(owner_.resized_, false))
        {
            gfx::window_resize(native, owner_.width, owner_.height);
        }
        if (!gfx::begin_frame(native))
        {
            return false;
        }
        ctx = native;
        return true;
    }

    void end_frame(gfx::context&) override { gfx::flush(*owner_.ctx_); }

private:
    window& owner_;
};

window::window(unsigned w, unsigned h, window_flags initial_flags)
    : scene{unit(w), unit(h)},
      screen{},
      ctx_{std::make_unique<gfx::window_context>()},
      target_{std::make_unique<sdl_target>(*this)}
{
    application_ = application::current();
    if (!application_)
    {
        throw std::logic_error("circle::window requires circle::application");
    }

    window_ = this;
    const auto update_title = [this] {
        runtime_service().require_owner_thread();
        SDL_SetWindowTitle(ctx_->window, title->c_str());
    };
    title.value_changed() += update_title;
    flags_writer_ =
        flags.intercept([this](change_request<window_flags>& request) {
            runtime_service().require_owner_thread();
            request.defer();
            const auto desired = native_window_flags(request.value());
            const auto current = SDL_GetWindowFlags(ctx_->window);
            for (const auto& mapping : window_flag_mappings)
            {
                if ((current ^ desired) & mapping.native_flag)
                {
                    const bool enabled = (desired & mapping.native_flag) != 0;
                    mapping.set(ctx_->window,
                                enabled != mapping.setter_inverted);
                }
            }
            flags_writer_.publish(effective_window_flags(ctx_->window));
        });
    visibility_writer_ = visibility.intercept(
        [this](change_request<window_visibility>& request) {
            request.defer();
            apply_visibility(request.value());
        });
    minimum_width_writer_ =
        minimum_width.intercept([this](change_request<int>& request) {
            request.defer();
            minimum_width_writer_.publish(std::max(0, request.value()));
            apply_minimum_size();
        });
    minimum_height_writer_ =
        minimum_height.intercept([this](change_request<int>& request) {
            request.defer();
            minimum_height_writer_.publish(std::max(0, request.value()));
            apply_minimum_size();
        });
    gfx::window_init(*ctx_, w, h, native_window_flags(initial_flags));
    set_platform_services(sdl_services());
    flags_writer_.publish(effective_window_flags(ctx_->window));
    update_title();
    screen.refresh(ctx_->window);
    width.value_changed() += [this]() { resized_ = true; };
    frame_rendered += [this] { refresh_input_panel(); };
    height.value_changed() += [this]() { resized_ = true; };

    application_->windows_.push_back(this);
#ifdef __EMSCRIPTEN__
    web_accessibility_ = std::make_unique<detail::web_accessibility>(*this);
    set_accessibility_adapter(web_accessibility_.get());
#endif
}

window::~window()
{
    application_->windows_.erase(std::remove(application_->windows_.begin(),
                                             application_->windows_.end(),
                                             this),
                                 application_->windows_.end());
    if (*visibility != window_visibility::hidden)
    {
        application_->window_closed();
    }
#ifdef __EMSCRIPTEN__
    detail::stop_web_text_input();
#endif
    set_platform_services({});
    set_accessibility_adapter(nullptr);
    gfx::window_destroy(*ctx_);
}

std::string window::renderer_name() const
{
    return gfx::renderer_name(*ctx_);
}
float window::device_pixel_ratio() const
{
    return ctx_->device_pixel_ratio;
}
bool window::hardware_accelerated() const
{
    return gfx::hardware_accelerated(*ctx_);
}

gfx::texture window::snapshot()
{
    if (std::exchange(resized_, false))
    {
        gfx::window_resize(*ctx_, width, height);
        SDL_SyncWindow(ctx_->window);
    }
    int pixel_width{};
    int pixel_height{};
    if (!gfx::window_size_in_pixels(*ctx_, pixel_width, pixel_height) ||
        width <= 0.0f || height <= 0.0f)
    {
        return {};
    }

    const auto ratio =
        static_cast<float>(pixel_width) / static_cast<float>(*width);
    if (!gfx::device_of(*ctx_))
    {
        return scene::snapshot(ratio);
    }
    texture_target target{static_cast<unsigned>(std::ceil(*width)),
                          static_cast<unsigned>(std::ceil(*height)), ratio};
    render_snapshot(target);
    return target.texture();
}

gfx::texture window::snapshot(float device_pixel_ratio, render_options options)
{
    return scene::snapshot(device_pixel_ratio, options);
}

void window::show()
{
    visibility = window_visibility::automatic_visibility;
}

void window::hide()
{
    visibility = window_visibility::hidden;
}

void window::show_minimized()
{
    visibility = window_visibility::minimized;
}

void window::show_maximized()
{
    visibility = window_visibility::maximized;
}

void window::show_normal()
{
    visibility = window_visibility::windowed;
}

void window::show_full_screen()
{
    visibility = window_visibility::full_screen;
}

bool window::close()
{
    runtime_service().require_owner_thread();
    if (closed_ || in_close_)
    {
        return true;
    }
    in_close_ = true;
    auto* owner = application_;
    close_event request;
    closing(request);
    if (!owner->has_window(this))
    {
        return true;
    }
    in_close_ = false;
    if (!request.accepted)
    {
        return false;
    }
    const bool was_visible = *visibility != window_visibility::hidden;
    closed_ = true;
    if (was_visible)
    {
        hide();
        owner->window_closed();
    }
    return true;
}

void window::apply_visibility(window_visibility mode)
{
    runtime_service().require_owner_thread();
    auto* native = ctx_->window;
    closed_ = closed_ && mode == window_visibility::hidden;
    if (mode == window_visibility::hidden)
    {
        gfx::window_show(*ctx_, false);
        refresh_visibility();
        return;
    }

    gfx::window_show(*ctx_, true);
    const auto state = SDL_GetWindowFlags(native);
    if (mode == window_visibility::full_screen)
    {
        if (state & SDL_WINDOW_MINIMIZED)
        {
            SDL_RestoreWindow(native);
        }
        SDL_SetWindowFullscreen(native, true);
    }
    else if (mode != window_visibility::automatic_visibility)
    {
        if (state & SDL_WINDOW_FULLSCREEN)
        {
            SDL_SetWindowFullscreen(native, false);
        }
        switch (mode)
        {
        case window_visibility::minimized:
            SDL_MinimizeWindow(native);
            break;
        case window_visibility::maximized:
            SDL_MaximizeWindow(native);
            break;
        case window_visibility::windowed:
            SDL_RestoreWindow(native);
            break;
        default:
            break;
        }
    }
    refresh_visibility();
}

void window::apply_minimum_size()
{
    runtime_service().require_owner_thread();
    SDL_SetWindowMinimumSize(ctx_->window, *minimum_width, *minimum_height);
    if (*width < *minimum_width)
    {
        width = unit(*minimum_width);
    }
    if (*height < *minimum_height)
    {
        height = unit(*minimum_height);
    }
}

void window::refresh_visibility()
{
    const auto state = SDL_GetWindowFlags(ctx_->window);
    auto mode = window_visibility::windowed;
    if (state & SDL_WINDOW_HIDDEN)
    {
        mode = window_visibility::hidden;
    }
    else if (state & SDL_WINDOW_MINIMIZED)
    {
        mode = window_visibility::minimized;
    }
    else if (state & SDL_WINDOW_FULLSCREEN)
    {
        mode = window_visibility::full_screen;
    }
    else if (state & SDL_WINDOW_MAXIMIZED)
    {
        mode = window_visibility::maximized;
    }
    visibility_writer_.publish(mode);
}

bool window::set_system_move_hit_test(std::function<bool(point)> hit_test)
{
    runtime_service().require_owner_thread();
    const SDL_HitTest callback = [](SDL_Window*, const SDL_Point* position,
                                    void* data) {
        const auto& owner = *static_cast<window*>(data);
        return detail::system_move_hit_test(owner.system_move_hit_test_,
                                            *position);
    };
    auto previous = std::exchange(system_move_hit_test_, std::move(hit_test));
    if (SDL_SetWindowHitTest(ctx_->window,
                             system_move_hit_test_ ? callback : nullptr, this))
    {
        return true;
    }
    system_move_hit_test_ = std::move(previous);
    SDL_SetWindowHitTest(ctx_->window,
                         system_move_hit_test_ ? callback : nullptr, this);
    return false;
}

namespace {

bool has_hint(input_method_hints hints, input_method_hints hint)
{
    return (hints & hint) != input_method_hints::none;
}

SDL_TextInputType sdl_text_input_type(input_method_hints hints)
{
    const bool digits = has_hint(hints, input_method_hints::digits_only);
    if (has_hint(hints, input_method_hints::hidden_text))
    {
        return digits ? SDL_TEXTINPUT_TYPE_NUMBER_PASSWORD_HIDDEN
                      : SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN;
    }
    if (digits || has_hint(hints, input_method_hints::formatted_numbers_only) ||
        has_hint(hints, input_method_hints::dialable_characters_only))
    {
        return SDL_TEXTINPUT_TYPE_NUMBER;
    }
    if (has_hint(hints, input_method_hints::email_characters_only))
    {
        return SDL_TEXTINPUT_TYPE_TEXT_EMAIL;
    }
    return SDL_TEXTINPUT_TYPE_TEXT;
}

SDL_Capitalization sdl_capitalization(input_method_hints hints)
{
    if (has_hint(hints, input_method_hints::uppercase_only) ||
        has_hint(hints, input_method_hints::prefer_uppercase))
    {
        return SDL_CAPITALIZE_LETTERS;
    }
    if (has_hint(hints, input_method_hints::no_auto_uppercase) ||
        has_hint(hints, input_method_hints::hidden_text) ||
        has_hint(hints, input_method_hints::lowercase_only) ||
        has_hint(hints, input_method_hints::email_characters_only) ||
        has_hint(hints, input_method_hints::url_characters_only))
    {
        return SDL_CAPITALIZE_NONE;
    }
    return SDL_CAPITALIZE_SENTENCES;
}

bool sdl_autocorrect(input_method_hints hints)
{
    return !has_hint(hints, input_method_hints::no_predictive_text) &&
           !has_hint(hints, input_method_hints::hidden_text) &&
           !has_hint(hints, input_method_hints::sensitive_data);
}

void start_sdl_text_input(SDL_Window* window, input_method_hints hints)
{
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetNumberProperty(properties, SDL_PROP_TEXTINPUT_TYPE_NUMBER,
                          sdl_text_input_type(hints));
    SDL_SetNumberProperty(properties, SDL_PROP_TEXTINPUT_CAPITALIZATION_NUMBER,
                          sdl_capitalization(hints));
    SDL_SetBooleanProperty(properties, SDL_PROP_TEXTINPUT_AUTOCORRECT_BOOLEAN,
                           sdl_autocorrect(hints));
    SDL_SetBooleanProperty(properties, SDL_PROP_TEXTINPUT_MULTILINE_BOOLEAN,
                           has_hint(hints, input_method_hints::multi_line));
    SDL_StartTextInputWithProperties(window, properties);
    SDL_DestroyProperties(properties);
}

void set_sdl_text_input_area(SDL_Window* window, rect area)
{
    SDL_Rect native{static_cast<int>(std::floor(area.x)),
                    static_cast<int>(std::floor(area.y)),
                    std::max(1, static_cast<int>(std::ceil(area.width))),
                    std::max(1, static_cast<int>(std::ceil(area.height)))};
    SDL_SetTextInputArea(window, &native, 0);
}

// SDL has no shape for some Qt cursors, which get the closest one.
SDL_SystemCursor system_cursor(cursor_shape shape)
{
    switch (shape)
    {
    case cursor_shape::cross_cursor:
        return SDL_SYSTEM_CURSOR_CROSSHAIR;
    case cursor_shape::wait_cursor:
        return SDL_SYSTEM_CURSOR_WAIT;
    case cursor_shape::busy_cursor:
        return SDL_SYSTEM_CURSOR_PROGRESS;
    case cursor_shape::i_beam_cursor:
        return SDL_SYSTEM_CURSOR_TEXT;
    case cursor_shape::size_ver_cursor:
    case cursor_shape::split_v_cursor:
        return SDL_SYSTEM_CURSOR_NS_RESIZE;
    case cursor_shape::size_hor_cursor:
    case cursor_shape::split_h_cursor:
        return SDL_SYSTEM_CURSOR_EW_RESIZE;
    case cursor_shape::size_b_diag_cursor:
        return SDL_SYSTEM_CURSOR_NESW_RESIZE;
    case cursor_shape::size_f_diag_cursor:
        return SDL_SYSTEM_CURSOR_NWSE_RESIZE;
    case cursor_shape::size_all_cursor:
        return SDL_SYSTEM_CURSOR_MOVE;
    case cursor_shape::forbidden_cursor:
        return SDL_SYSTEM_CURSOR_NOT_ALLOWED;
    case cursor_shape::pointing_hand_cursor:
    case cursor_shape::open_hand_cursor:
    case cursor_shape::closed_hand_cursor:
        return SDL_SYSTEM_CURSOR_POINTER;
    case cursor_shape::arrow_cursor:
    case cursor_shape::up_arrow_cursor:
    case cursor_shape::whats_this_cursor:
    case cursor_shape::blank_cursor:
        break;
    }
    return SDL_SYSTEM_CURSOR_DEFAULT;
}

void set_sdl_cursor(cursor_shape shape)
{
    if (shape == cursor_shape::blank_cursor)
    {
        SDL_HideCursor();
        return;
    }
    static std::unordered_map<SDL_SystemCursor, SDL_Cursor*> cache;
    const auto system = system_cursor(shape);
    auto& cursor = cache[system];
    if (!cursor)
    {
        cursor = SDL_CreateSystemCursor(system);
    }
    if (cursor)
    {
        SDL_SetCursor(cursor);
    }
    SDL_ShowCursor();
}

// The SDL port of Emscripten has no dialogs.
#ifndef __EMSCRIPTEN__
// SDL reads the strings and filters until it calls back.
struct pending_file_dialog
{
    explicit pending_file_dialog(file_dialog_request value)
        : request{std::move(value)}
    {
        patterns.reserve(request.filters.size());
        for (const auto& filter : request.filters)
        {
            std::string pattern;
            for (const auto& extension : filter.extensions)
            {
                pattern += (pattern.empty() ? "" : ";") + extension;
            }
            patterns.push_back(pattern.empty() ? "*" : pattern);
            filters.push_back({filter.name.c_str(), patterns.back().c_str()});
        }
    }

    file_dialog_request request;
    std::vector<std::string> patterns;
    std::vector<SDL_DialogFileFilter> filters;
};

void SDLCALL finish_file_dialog(void* data, const char* const* files, int)
{
    const std::unique_ptr<pending_file_dialog> pending{
        static_cast<pending_file_dialog*>(data)};
    if (!files)
    {
        report_diagnostic({diagnostic_category::other,
                           std::string{"Could not show the file dialog: "} +
                               SDL_GetError()});
    }
    std::vector<std::string> paths;
    for (; files && *files; ++files)
    {
        paths.emplace_back(*files);
    }
    pending->request.finish(std::move(paths));
}

void show_sdl_file_dialog(SDL_Window* window, file_dialog_request request)
{
    using kind = file_dialog_request::kind_t;
    const auto type = request.kind == kind::open_folder
                          ? SDL_FILEDIALOG_OPENFOLDER
                      : request.kind == kind::save_file
                          ? SDL_FILEDIALOG_SAVEFILE
                          : SDL_FILEDIALOG_OPENFILE;
    auto pending = std::make_unique<pending_file_dialog>(std::move(request));
    const auto& shown = pending->request;
    const auto properties = SDL_CreateProperties();
    const auto set_text = [&](const char* name, const std::string& value) {
        if (!value.empty())
        {
            SDL_SetStringProperty(properties, name, value.c_str());
        }
    };
    set_text(SDL_PROP_FILE_DIALOG_TITLE_STRING, shown.title);
    set_text(SDL_PROP_FILE_DIALOG_ACCEPT_STRING, shown.accept_label);
    set_text(SDL_PROP_FILE_DIALOG_CANCEL_STRING, shown.reject_label);
    set_text(SDL_PROP_FILE_DIALOG_LOCATION_STRING, shown.location);
    SDL_SetPointerProperty(properties, SDL_PROP_FILE_DIALOG_WINDOW_POINTER,
                           window);
    SDL_SetBooleanProperty(properties, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN,
                           shown.kind == kind::open_files);
    if (!pending->filters.empty())
    {
        SDL_SetPointerProperty(properties, SDL_PROP_FILE_DIALOG_FILTERS_POINTER,
                               pending->filters.data());
        SDL_SetNumberProperty(properties, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER,
                              static_cast<Sint64>(pending->filters.size()));
    }
    SDL_ShowFileDialogWithProperties(type, finish_file_dialog,
                                     pending.release(), properties);
    SDL_DestroyProperties(properties);
}
#endif

std::string sdl_clipboard_text()
{
    char* value = SDL_GetClipboardText();
    if (!value)
    {
        return {};
    }
    std::string result{value};
    SDL_free(value);
    return result;
}

} // namespace

void window::refresh_input_panel()
{
    // SDL reports whether a screen keyboard is shown, but not where.
    const bool shown = SDL_ScreenKeyboardShown(ctx_->window);
    if (shown != *input_panel_visible)
    {
        set_input_panel_state(shown);
    }
}

platform_services window::sdl_services()
{
    circle::platform_services result;
    result.set_cursor = set_sdl_cursor;
    result.start_text_input = [this](input_method_hints hints) {
        start_sdl_text_input(ctx_->window, hints);
        refresh_input_panel();
#ifdef __EMSCRIPTEN__
        detail::start_web_text_input(*this, hints);
#endif
    };
    result.stop_text_input = [this] {
        SDL_StopTextInput(ctx_->window);
        refresh_input_panel();
#ifdef __EMSCRIPTEN__
        detail::stop_web_text_input();
#endif
    };
    result.set_text_input_area = [this](rect area) {
        set_sdl_text_input_area(ctx_->window, area);
#ifdef __EMSCRIPTEN__
        detail::set_web_text_input_area(area);
#endif
    };
    result.read_clipboard = sdl_clipboard_text;
    result.write_clipboard = [](std::string_view value) {
        const std::string text{value};
        SDL_SetClipboardText(text.c_str());
#ifdef __EMSCRIPTEN__
        detail::write_web_clipboard(text);
#endif
    };
#ifdef __EMSCRIPTEN__
    if (detail::web_clipboard_readable())
    {
        result.request_clipboard =
            [](std::function<void(std::string)> receive) {
                detail::read_web_clipboard(
                    [receive = std::move(receive)](
                        std::optional<std::string> text) {
                        receive(text ? std::move(*text) : sdl_clipboard_text());
                    });
            };
    }
#else
    result.show_file_dialog = [this](file_dialog_request request) {
        show_sdl_file_dialog(ctx_->window, std::move(request));
    };
#endif
    return result;
}

void window::handle_sdl_event(const gfx::event& ev)
{
    switch (ev.type)
    {
    case SDL_EVENT_WINDOW_RESIZED:
        if (ctx_->id == ev.window.windowID)
        {
            on_resized(ev.window.data1, ev.window.data2);
        }
        break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (ctx_->id == ev.window.windowID)
        {
            close();
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (ctx_->id == ev.window.windowID)
        {
            cancel_pointer_sequence();
        }
        break;
    case SDL_EVENT_WINDOW_SHOWN:
    case SDL_EVENT_WINDOW_HIDDEN:
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
    case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
        if (ctx_->id == ev.window.windowID)
        {
            request_update();
            refresh_visibility();
        }
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        if (ctx_->id == ev.window.windowID)
        {
            request_update();
        }
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        if (ctx_->id == ev.window.windowID)
        {
            screen.refresh(ctx_->window);
            request_update();
        }
        break;
    case SDL_EVENT_DISPLAY_ORIENTATION:
    case SDL_EVENT_DISPLAY_ADDED:
    case SDL_EVENT_DISPLAY_REMOVED:
    case SDL_EVENT_DISPLAY_MOVED:
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
        screen.refresh(ctx_->window);
        request_update();
        break;
    case SDL_EVENT_WINDOW_EXPOSED:
        if (ctx_->id == ev.window.windowID)
        {
            redraw();
        }
        break;
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_POSITION:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT:
    case SDL_EVENT_DROP_COMPLETE:
        if (ctx_->id == ev.drop.windowID)
        {
            handle_drop_event(ev);
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_TEXT_INPUT:
    case SDL_EVENT_TEXT_EDITING:
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_CANCELED:
    case SDL_EVENT_PEN_DOWN:
    case SDL_EVENT_PEN_UP:
    case SDL_EVENT_PEN_MOTION:
    case SDL_EVENT_PEN_AXIS:
        if (ctx_->id == sdl_input_window_id(ev))
        {
            send_sdl_input_event(*this, ev);
        }
        break;
    default:
        break;
    }
}

void window::redraw()
{
    render(*target_);
}

void window::set_vsync(bool enabled)
{
    gfx::set_vsync(*ctx_, enabled);
}

void window::render_if_dirty()
{
    render_if_needed(*target_);
}

void window::on_resized(int w, int h)
{
    width = w;
    height = h;
    request_update();
}

void window::handle_drop_event(const gfx::event& ev)
{
    if (ev.type == SDL_EVENT_DROP_POSITION)
    {
        last_drop_position_ = {ev.drop.x, ev.drop.y};
    }
    if (ev.type == SDL_EVENT_DROP_BEGIN || !external_drop_)
    {
        external_drop_ =
            std::make_unique<detail::external_drop>(*this, last_drop_position_);
    }
    switch (ev.type)
    {
    case SDL_EVENT_DROP_POSITION:
        external_drop_->move(last_drop_position_);
        break;
    case SDL_EVENT_DROP_FILE:
        if (ev.drop.data)
        {
            external_drop_->add_file(ev.drop.data);
        }
        break;
    case SDL_EVENT_DROP_TEXT:
        if (ev.drop.data)
        {
            external_drop_->add_text(ev.drop.data);
        }
        // SDL's Emscripten backend sends no completion after dropped text.
        external_drop_->finish();
        external_drop_.reset();
        break;
    case SDL_EVENT_DROP_COMPLETE:
        external_drop_->finish();
        external_drop_.reset();
        break;
    default:
        break;
    }
}

} // namespace circle
