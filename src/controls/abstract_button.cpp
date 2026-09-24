#include <circle/controls/abstract_button.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>

namespace circle {

abstract_button::abstract_button()
{
    text.value_changed() += [this] {
        update_implicit_size();
        redraw();
    };
    checkable.value_changed() += [this] { redraw(); };
    checked.value_changed() += [this] { redraw(); };
    enabled.value_changed() += [this](bool value) {
        if (!value)
        {
            hovered = false;
            pressed = false;
        }
        redraw();
    };
    key_pressed += [this](key_event& ev) {
        if (!focus || !effectively_enabled() || ev.auto_repeat)
            return;
        if (ev.key == key_code::space || ev.key == key_code::return_key ||
            ev.key == key_code::return2 ||
            ev.key == key_code::keypad_enter)
        {
            activate();
            ev.accepted = true;
        }
    };
}

void abstract_button::on_event(const event& ev)
{
    const bool was_pressed = *pressed;
    control::on_event(ev);
    if (ev.type == event_type::sdl &&
        ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_UP &&
        ev.sdl->button.button == SDL_BUTTON_LEFT && was_pressed && hovered &&
        effectively_enabled())
    {
        activate();
    }
}

bool abstract_button::next_check_state() const
{
    return !*checked;
}

void abstract_button::activate()
{
    if (!effectively_enabled())
        return;
    if (checkable)
    {
        const bool next = next_check_state();
        if (next != *checked)
        {
            checked = next;
            toggled();
        }
    }
    clicked();
}

} // namespace circle
