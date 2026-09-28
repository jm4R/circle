#include <circle/controls/control.hpp>

#include <circle/scene.hpp>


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
    if (auto* owner = const_cast<control*>(this)->scene())
    {
        return *owner->theme;
    }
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

void control::cancel_pointer_state()
{
    hovered = false;
    pressed = false;
}

void control::on_event(event& ev)
{
    if (ev.type != event_type::pointer)
        return;

    if (!effectively_enabled())
    {
        hovered = false;
        pressed = false;
        return;
    }

    switch (ev.pointer.type)
    {
    case pointer_event_type::move:
        hovered = contains_point(ev.pointer.position.x, ev.pointer.position.y);
        break;
    case pointer_event_type::press:
        if (ev.pointer.button == mouse_button::left &&
            contains_point(ev.pointer.position.x, ev.pointer.position.y))
        {
            hovered = true;
            pressed = true;
            focus = true;
            ev.pointer.accepted = true;
        }
        break;
    case pointer_event_type::release:
        if (ev.pointer.button == mouse_button::left)
        {
            const bool handled = pressed;
            hovered = contains_point(ev.pointer.position.x, ev.pointer.position.y);
            pressed = false;
            ev.pointer.accepted = handled;
        }
        break;
    default:
        break;
    }
}

} // namespace circle
