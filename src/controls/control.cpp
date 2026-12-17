#include <circle/controls/control.hpp>

#include <circle/scene.hpp>

namespace circle {

control::control()
{
    cursor = "pointer";
    redraw_on(hovered, pressed, active_focus, visual_focus);
    auto update_visual_focus = [this] {
        const auto reason = *focus_reason_;
        set_visual_focus(*active_focus &&
                         (reason == circle::focus_reason::tab ||
                          reason == circle::focus_reason::backtab ||
                          reason == circle::focus_reason::shortcut));
    };
    active_focus.value_changed() += update_visual_focus;
    focus_reason_.value_changed() += update_visual_focus;
    focus_policy.value_changed() += [this](circle::focus_policy policy) {
        active_focus_on_tab =
            has_focus_policy(policy, circle::focus_policy::tab_focus);
    };
    update_implicit_size();
}

bool control::effectively_enabled() const
{
    for (const item* current = this; current; current = current->parent().get())
    {
        if (!current->enabled)
        {
            return false;
        }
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

void control::on_hover(bool inside)
{
    set_hovered(inside && effectively_enabled());
}

void control::cancel_pointer_state()
{
    set_hovered(false);
    pressed_ = false;
}

void control::on_event(event& ev)
{
    if (ev.type != event_type::pointer)
    {
        return;
    }

    if (!effectively_enabled())
    {
        set_hovered(false);
        pressed_ = false;
        return;
    }

    switch (ev.pointer.type)
    {
    case pointer_event_type::move:
        set_hovered(
            contains_point(ev.pointer.position.x, ev.pointer.position.y));
        break;
    case pointer_event_type::press:
        if (ev.pointer.button == mouse_button::left &&
            contains_point(ev.pointer.position.x, ev.pointer.position.y))
        {
            set_hovered(true);
            pressed_ = true;
            if (has_focus_policy(focus_policy,
                                 circle::focus_policy::click_focus))
            {
                force_active_focus(circle::focus_reason::mouse);
            }
            ev.pointer.accepted = true;
        }
        break;
    case pointer_event_type::release:
        if (ev.pointer.button == mouse_button::left)
        {
            set_hovered(
                contains_point(ev.pointer.position.x, ev.pointer.position.y));
            pressed_ = false;
        }
        break;
    default:
        break;
    }
}

} // namespace circle
