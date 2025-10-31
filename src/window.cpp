#include <circle/window.hpp>

#include <circle/application.hpp>
#include <circle/reactive/bind.hpp>

#include "private/circle_sdl.hpp"

#include <algorithm>
#include <cassert>

namespace circle {

window::window(unsigned w, unsigned h)
    : width{unit(w)},
      height{unit(h)},
      content_item{make_ptr<window_content_item>(*this)}
{
    assert(app);

    sdl::window_init(ctx_, width, height);
    sdl::set_color(ctx_, 0xff, 0xff, 0xff, 0xff);
    sdl::clear(ctx_);
    content_item->width = BIND_EQ(width);
    content_item->height = BIND_EQ(height);
    width.value_changed() += [this]() {
        resized_ = true;
        request_update();
    };
    height.value_changed() += [this]() {
        resized_ = true;
        request_update();
    };

    app->windows_.push_back(this);
}

window::~window()
{
    app->windows_.erase(
        std::remove(app->windows_.begin(), app->windows_.end(), this),
        app->windows_.end());
    sdl::window_destroy(ctx_);
}

void window::show()
{
    sdl::window_show(ctx_, true);
}

void window::request_update()
{
    if (!std::exchange(dirty_, true))
    {
        const auto ev = event{event_type::render};
        circle::app->post_event(ev);
    }
}

void window::handle_event(const event& ev)
{
    if (ev.type == event_type::sdl)
    {
        switch (ev.sdl->type)
        {
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (ctx_.id == ev.sdl->window.windowID)
            {
                on_resized(ev.sdl->window.data1, ev.sdl->window.data2);
            }
            break;
        case SDL_EVENT_WINDOW_EXPOSED:
            if (ctx_.id == ev.sdl->window.windowID)
            {
                redraw();
            }
            break;
        case SDL_EVENT_WINDOW_SHOWN:
        case SDL_EVENT_WINDOW_HIDDEN:
        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        case SDL_EVENT_WINDOW_HIT_TEST:
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            break;
        }
    }
    else if (ev.type == event_type::render)
    {
        redraw();
    }
}

void window::redraw()
{
    if (std::exchange(resized_, false))
    {
        sdl::window_resize(ctx_, width, height);
    }
    sdl::set_color(ctx_, 0xff, 0xff, 0xff, 0xff);
    sdl::clear(ctx_);
    content_item->render(ctx_);
    sdl::flush(ctx_);
    dirty_ = false;
}

void window::on_resized(int w, int h)
{
    width = w;
    height = h;
    request_update();
}

} // namespace circle
