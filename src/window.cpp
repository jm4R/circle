#include <circle/window.hpp>

#include <circle/application.hpp>
#include <circle/sdl_input_adapter.hpp>

#include "private/drag_session.hpp"
#include "private/gfx.hpp"
#include "private/web_accessibility.hpp"
#include "private/web_text_input.hpp"
#include "private/window_services.hpp"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_properties.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace circle {

bool window::start_system_move()
{
    runtime_service().require_owner_thread();
    if (!detail::start_system_move(ctx_.window))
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
        auto& native = owner_.ctx_;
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

    void end_frame(gfx::context&) override { gfx::flush(owner_.ctx_); }

private:
    window& owner_;
};

window::window(unsigned w, unsigned h, bool borderless)
    : scene{unit(w), unit(h)},
      screen{},
      target_{std::make_unique<sdl_target>(*this)}
{
    application_ = application::current();
    if (!application_)
    {
        throw std::logic_error("circle::window requires circle::application");
    }

    window_ = this;
    gfx::window_init(ctx_, w, h, borderless);
    screen.refresh(ctx_.window);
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
#ifdef __EMSCRIPTEN__
    detail::stop_web_text_input();
#endif
    set_accessibility_adapter(nullptr);
    gfx::window_destroy(ctx_);
}

std::string window::renderer_name() const
{
    return gfx::renderer_name(ctx_);
}
bool window::hardware_accelerated() const
{
    return gfx::hardware_accelerated(ctx_);
}

gfx::texture window::snapshot()
{
    if (std::exchange(resized_, false))
    {
        gfx::window_resize(ctx_, width, height);
        SDL_SyncWindow(ctx_.window);
    }
    int pixel_width{};
    int pixel_height{};
    if (!gfx::window_size_in_pixels(ctx_, pixel_width, pixel_height) ||
        width <= 0.0f || height <= 0.0f)
    {
        return {};
    }

    const auto ratio =
        static_cast<float>(pixel_width) / static_cast<float>(*width);
    if (!ctx_.device)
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
    gfx::window_show(ctx_, true);
}

bool window::borderless() const
{
    runtime_service().require_owner_thread();
    return (SDL_GetWindowFlags(ctx_.window) & SDL_WINDOW_BORDERLESS) != 0;
}

bool window::set_borderless(bool borderless)
{
    runtime_service().require_owner_thread();
    return SDL_SetWindowBordered(ctx_.window, !borderless) &&
           this->borderless() == borderless;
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
    if (SDL_SetWindowHitTest(ctx_.window,
                             system_move_hit_test_ ? callback : nullptr, this))
    {
        return true;
    }
    system_move_hit_test_ = std::move(previous);
    SDL_SetWindowHitTest(ctx_.window,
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

} // namespace

void window::start_text_input(input_method_hints hints)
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
    SDL_StartTextInputWithProperties(ctx_.window, properties);
    SDL_DestroyProperties(properties);
    refresh_input_panel();
#ifdef __EMSCRIPTEN__
    detail::start_web_text_input(*this, hints);
#endif
}

void window::stop_text_input()
{
    SDL_StopTextInput(ctx_.window);
    refresh_input_panel();
#ifdef __EMSCRIPTEN__
    detail::stop_web_text_input();
#endif
}

void window::refresh_input_panel()
{
    // SDL reports whether a screen keyboard is shown, but not where.
    const bool shown = SDL_ScreenKeyboardShown(ctx_.window);
    if (shown != *input_panel_visible)
    {
        set_input_panel_state(shown);
    }
}

void window::set_text_input_area(rect area)
{
    SDL_Rect native{static_cast<int>(std::floor(area.x)),
                    static_cast<int>(std::floor(area.y)),
                    std::max(1, static_cast<int>(std::ceil(area.width))),
                    std::max(1, static_cast<int>(std::ceil(area.height)))};
    SDL_SetTextInputArea(ctx_.window, &native, 0);
#ifdef __EMSCRIPTEN__
    detail::set_web_text_input_area(area);
#endif
}

void window::set_cursor(const char* cursor_name)
{
    static std::unordered_map<std::string, SDL_SystemCursor> cursor_map = {
        {"default", SDL_SYSTEM_CURSOR_DEFAULT},
        {"pointer", SDL_SYSTEM_CURSOR_POINTER},
        {"crosshair", SDL_SYSTEM_CURSOR_CROSSHAIR},
        {"wait", SDL_SYSTEM_CURSOR_WAIT},
        {"text", SDL_SYSTEM_CURSOR_TEXT},
        {"size_horizontal", SDL_SYSTEM_CURSOR_EW_RESIZE},
        {"size_vertical", SDL_SYSTEM_CURSOR_NS_RESIZE},
        {"size_all", SDL_SYSTEM_CURSOR_MOVE},
        {"hand", SDL_SYSTEM_CURSOR_POINTER},
    };

    static std::unordered_map<SDL_SystemCursor, SDL_Cursor*> cursor_cache;

    auto it = cursor_map.find(cursor_name);
    if (it == cursor_map.end())
    {
        return;
    }

    SDL_SystemCursor sys_cursor = it->second;
    SDL_Cursor* cursor = nullptr;

    auto cache_it = cursor_cache.find(sys_cursor);
    if (cache_it != cursor_cache.end())
    {
        cursor = cache_it->second;
    }
    else
    {
        cursor = SDL_CreateSystemCursor(sys_cursor);
        cursor_cache[sys_cursor] = cursor;
    }

    if (cursor)
    {
        SDL_SetCursor(cursor);
    }
}

std::string window::clipboard_text() const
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

void window::set_clipboard_text(const std::string& text)
{
    SDL_SetClipboardText(text.c_str());
#ifdef __EMSCRIPTEN__
    detail::write_web_clipboard(text);
#endif
}

void window::request_clipboard_text(
    std::function<void(std::string)> receive) const
{
#ifdef __EMSCRIPTEN__
    detail::read_web_clipboard(
        [receive = std::move(receive)](std::optional<std::string> text) {
            if (text)
            {
                receive(std::move(*text));
                return;
            }
            char* own = SDL_GetClipboardText();
            receive(own ? own : "");
            SDL_free(own);
        });
#else
    receive(clipboard_text());
#endif
}

bool window::has_asynchronous_clipboard() const
{
#ifdef __EMSCRIPTEN__
    return detail::web_clipboard_readable();
#else
    return false;
#endif
}

void window::handle_sdl_event(const gfx::event& ev)
{
    switch (ev.type)
    {
    case SDL_EVENT_WINDOW_RESIZED:
        if (ctx_.id == ev.window.windowID)
        {
            on_resized(ev.window.data1, ev.window.data2);
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (ctx_.id == ev.window.windowID)
        {
            cancel_pointer_sequence();
        }
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESTORED:
        if (ctx_.id == ev.window.windowID)
        {
            request_update();
        }
        break;
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        if (ctx_.id == ev.window.windowID)
        {
            screen.refresh(ctx_.window);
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
        screen.refresh(ctx_.window);
        request_update();
        break;
    case SDL_EVENT_WINDOW_EXPOSED:
        if (ctx_.id == ev.window.windowID)
        {
            redraw();
        }
        break;
    case SDL_EVENT_DROP_BEGIN:
    case SDL_EVENT_DROP_POSITION:
    case SDL_EVENT_DROP_FILE:
    case SDL_EVENT_DROP_TEXT:
    case SDL_EVENT_DROP_COMPLETE:
        if (ctx_.id == ev.drop.windowID)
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
        if (ctx_.id == sdl_input_window_id(ev))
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
    gfx::set_vsync(ctx_, enabled);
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
