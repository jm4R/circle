#include <circle/mouse_area.hpp>

#include <private/gfx.hpp>

namespace circle {

mouse_area::mouse_area() = default;

bool mouse_area::is_mouse_target() const
{
    return enabled;
}

void mouse_area::on_event(const event& ev)
{
    if (ev.type != event_type::sdl || !enabled)
    {
        return;
    }

    if (ev.sdl->type == SDL_EVENT_MOUSE_MOTION)
    {
        const auto rx = render_x();
        const auto ry = render_y();
        contains_mouse =
            (ev.sdl->motion.x >= rx && ev.sdl->motion.y >= ry &&
             ev.sdl->motion.x < rx + width && ev.sdl->motion.y < ry + height);
        contains_press = contains_mouse && pressed;
    }
    else if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    {
        if (!contains_mouse)
        {
            return;
        }
        press_inside_ = true;
        pressed = true;
        contains_press = true;
    }
    else if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_UP)
    {
        if (!press_inside_)
        {
            return;
        }
        press_inside_ = false;
        pressed = false;
        contains_press = false;
        if (contains_mouse)
        {
            clicked();
        }
    }
}

} // namespace circle