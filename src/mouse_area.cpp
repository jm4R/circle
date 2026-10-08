#include <circle/mouse_area.hpp>

#include <private/gfx.hpp>

namespace circle {

mouse_area::mouse_area() = default;

bool mouse_area::is_mouse_target() const
{
    return enabled;
}

void mouse_area::cancel_pointer_state()
{
    contains_mouse = false;
    pressed = false;
    contains_press = false;
    press_inside_ = false;
}

void mouse_area::on_event(event& ev)
{
    if (ev.type != event_type::pointer || !enabled)
    {
        return;
    }

    const auto update_contains = [this, &ev] {
        const auto x = ev.pointer.position.x;
        const auto y = ev.pointer.position.y;
        contains_mouse = contains_point(x, y);
        if (!contains_mouse)
            return;
        for (auto* ancestor = parent.get(); ancestor;
             ancestor = ancestor->parent.get())
        {
            if (ancestor->clip && !ancestor->contains_point(x, y))
            {
                contains_mouse = false;
                return;
            }
        }
    };

    if (ev.pointer.type == pointer_event_type::move)
    {
        update_contains();
        contains_press = contains_mouse && pressed;
    }
    else if (ev.pointer.type == pointer_event_type::press)
    {
        update_contains();
        if (!contains_mouse)
            return;
        const auto local = map_to_local(ev.pointer.position.x,
                                        ev.pointer.position.y);
        mouse_event mouse;
        mouse.x = local.first;
        mouse.y = local.second;
        mouse.button = ev.pointer.button;
        mouse.buttons = ev.pointer.buttons;
        mouse.modifiers = ev.pointer.modifiers;
        pressed_changed(mouse);
        if (!mouse.accepted)
            return;
        press_inside_ = true;
        pressed = true;
        contains_press = true;
        ev.pointer.accepted = true;
    }
    else if (ev.pointer.type == pointer_event_type::release)
    {
        // pressed means any button is down, so the press ends with the last
        // one.
        if (!press_inside_ || ev.pointer.buttons != mouse_buttons::none)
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
