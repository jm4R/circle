#include <circle/window.hpp>

#include <circle/application.hpp>
#include <circle/sdl_input_adapter.hpp>

#include "private/gfx.hpp"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_mouse.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace circle {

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

window::window(unsigned w, unsigned h)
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
    gfx::window_init(ctx_, w, h);
    screen.refresh(ctx_.window);
    width.value_changed() += [this]() { resized_ = true; };
    height.value_changed() += [this]() { resized_ = true; };

    application_->windows_.push_back(this);
}

window::~window()
{
    application_->windows_.erase(
        std::remove(application_->windows_.begin(), application_->windows_.end(), this),
        application_->windows_.end());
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
        return {};

    const auto ratio =
        static_cast<float>(pixel_width) / static_cast<float>(*width);
    if (ctx_.device)
    {
        texture_target target{static_cast<unsigned>(std::ceil(*width)),
                              static_cast<unsigned>(std::ceil(*height)), ratio};
        const auto result = render_snapshot(target);
        if (result == render_result::busy)
            throw std::logic_error(
                "window::snapshot cannot run during rendering");
        if (result == render_result::target_unavailable)
            throw std::runtime_error("window::snapshot target is unavailable");
        return target.texture();
    }
    raster_target target{static_cast<unsigned>(std::ceil(*width)),
                         static_cast<unsigned>(std::ceil(*height)), ratio};
    const auto result = render_snapshot(target);
    if (result == render_result::busy)
        throw std::logic_error("window::snapshot cannot run during rendering");
    if (result == render_result::target_unavailable)
        throw std::runtime_error("window::snapshot target is unavailable");
    return target.texture();
}

void window::show()
{
    gfx::window_show(ctx_, true);
}

void window::start_text_input()
{
    SDL_StartTextInput(ctx_.window);
}

void window::stop_text_input()
{
    SDL_StopTextInput(ctx_.window);
}

void window::set_text_input_area(rect area)
{
    SDL_Rect native{static_cast<int>(std::floor(area.x)),
                    static_cast<int>(std::floor(area.y)),
                    std::max(1, static_cast<int>(std::ceil(area.width))),
                    std::max(1, static_cast<int>(std::ceil(area.height)))};
    SDL_SetTextInputArea(ctx_.window, &native, 0);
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
        return {};
    std::string result{value};
    SDL_free(value);
    return result;
}

void window::set_clipboard_text(const std::string& text)
{
    SDL_SetClipboardText(text.c_str());
}

void window::handle_sdl_event(const gfx::event& ev)
{
    switch (ev.type)
    {
    case SDL_EVENT_WINDOW_RESIZED:
        if (ctx_.id == ev.window.windowID)
            on_resized(ev.window.data1, ev.window.data2);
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
            request_update();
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
            redraw();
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
            send_sdl_input_event(*this, ev);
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

} // namespace circle
