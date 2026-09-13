#include <circle/controls/control.hpp>

#include <circle/window.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>

namespace circle {

control::control()
{
    cursor = "pointer";
    redraw_on(hovered, pressed);
    update_implicit_size();
}

bool control::effectively_enabled() const
{
    for (const item* current = this; current; current = current->parent.get())
    {
        if (!current->enabled)
            return false;
    }
    return true;
}

bool control::is_mouse_target() const
{
    return effectively_enabled();
}

circle::theme control::resolved_theme() const
{
    if (auto* owner = const_cast<control*>(this)->window())
        return *owner->theme;
    return light_theme();
}

void control::update_implicit_size()
{
    implicit_height = resolved_theme().control_height;
}

void control::on_theme_changed()
{
    update_implicit_size();
    redraw();
}

void control::on_event(const event& ev)
{
    if (ev.type != event_type::sdl)
        return;

    if (!effectively_enabled())
    {
        hovered = false;
        pressed = false;
        return;
    }

    switch (ev.sdl->type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        hovered = contains_point(ev.sdl->motion.x, ev.sdl->motion.y);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ev.sdl->button.button == SDL_BUTTON_LEFT &&
            contains_point(ev.sdl->button.x, ev.sdl->button.y))
        {
            hovered = true;
            pressed = true;
            focus = true;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ev.sdl->button.button == SDL_BUTTON_LEFT)
        {
            hovered = contains_point(ev.sdl->button.x, ev.sdl->button.y);
            pressed = false;
        }
        break;
    default:
        break;
    }
}

} // namespace circle
