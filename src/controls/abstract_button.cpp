#include <circle/accessibility.hpp>
#include <circle/controls/abstract_button.hpp>
#include <circle/controls/button_group.hpp>

#include "private/mnemonic.hpp"

#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <algorithm>

namespace circle {

abstract_button::abstract_button()
{
    focus_policy = circle::focus_policy::strong_focus;
    text.value_changed() += [this](const std::string& value) {
        auto parsed = detail::parse_mnemonic(value);
        label_text_ = std::move(parsed.display);
        const bool marked = parsed.underline_start != parsed.none;
        mnemonic_start_ = marked ? parsed.underline_start : 0;
        mnemonic_end_ = marked ? parsed.underline_end : 0;
        mnemonic_key_ = parsed.key;
        update_implicit_size();
        redraw();
    };
    checkable.value_changed() += [this] { redraw(); };
    checked.value_changed() += [this](bool value) {
        if (group_)
        {
            group_->update_checked(*this, value);
        }
        else if (value && auto_exclusive)
        {
            uncheck_auto_exclusive_siblings();
        }
        redraw();
    };
    enabled.value_changed() += [this](bool value) {
        if (!value)
        {
            cancel_pointer_state();
        }
        redraw();
    };
    key_pressed.connect_own([this](key_event& ev) {
        if (!active_focus || !effectively_enabled() || ev.auto_repeat)
        {
            return;
        }
        if (accepts_click_key(ev.key))
        {
            held_ = false;
            pressed_ = true;
            if (auto_repeat)
            {
                start_hold_timer();
            }
            ev.accepted = true;
        }
    });
    key_released.connect_own([this](key_event& ev) {
        if (ev.auto_repeat || !pressed || !active_focus)
        {
            return;
        }
        if (accepts_click_key(ev.key))
        {
            stop_hold_timer();
            pressed_ = false;
            auto self = item::tracking_from(this);
            released();
            if (self && !self->held_)
            {
                self->activate();
            }
            ev.accepted = true;
        }
    });
}

abstract_button::~abstract_button() = default;

void abstract_button::start_hold_timer()
{
    stop_hold_timer();
    auto* owner = scene() ? &scene()->runtime_service() : runtime::current();
    if (!owner)
    {
        return;
    }
    hold_timer_ = make_ptr<timer>(*owner);
    if (auto_repeat)
    {
        // QQuickAbstractButton waits the delay, then repeats every interval:
        // each repeat is a release and a click while the button stays down.
        hold_timer_->interval =
            static_cast<unsigned>(std::max(1, *auto_repeat_delay));
        hold_timer_->triggered += [this, repeating = false]() mutable {
            if (!pressed || !effectively_enabled())
            {
                return;
            }
            if (!repeating)
            {
                repeating = true;
                hold_timer_->interval =
                    static_cast<unsigned>(std::max(1, *auto_repeat_interval));
                hold_timer_->repeat = true;
                hold_timer_->restart();
                return;
            }
            auto self = item::tracking_from(this);
            released();
            if (self)
            {
                activate();
            }
        };
        hold_timer_->restart();
        return;
    }
    hold_timer_->interval = 800;
    hold_timer_->triggered += [this] {
        if (pressed && effectively_enabled())
        {
            held_ = true;
            press_and_hold();
        }
    };
    hold_timer_->restart();
}

void abstract_button::stop_hold_timer()
{
    if (hold_timer_)
    {
        hold_timer_->stop();
        hold_timer_ = nullptr;
    }
}

void abstract_button::cancel_pointer_state()
{
    const bool was_pressed = *pressed;
    pointer_down_ = false;
    stop_hold_timer();
    control::cancel_pointer_state();
    if (was_pressed)
    {
        canceled();
    }
}

void abstract_button::on_event(event& ev)
{
    const bool was_pointer_down = pointer_down_;
    control::on_event(ev);
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::press && pressed)
    {
        pointer_down_ = true;
        held_ = false;
        double_click_ = ev.pointer.click_count >= 2 &&
                        ev.pointer.button == mouse_button::left &&
                        double_clicked.connected();
        start_hold_timer();
        if (double_click_)
        {
            double_clicked();
        }
    }
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::cancel)
    {
        cancel_pointer_state();
    }
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::move)
    {
        // Like QQuickAbstractButton, a held button is pressed only while the
        // pointer is over it.
        if (pointer_down_)
        {
            const bool was_inside = *pressed;
            pressed_ = *hovered;
            if (*pressed && !was_inside && auto_repeat)
            {
                start_hold_timer();
            }
        }
        if (!hovered)
        {
            stop_hold_timer();
        }
    }
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::release &&
        ev.pointer.button == mouse_button::left && was_pointer_down)
    {
        pointer_down_ = false;
        stop_hold_timer();
        if (hovered && effectively_enabled())
        {
            auto self = item::tracking_from(this);
            released();
            if (self && !self->held_ && !self->double_click_)
            {
                self->activate();
            }
        }
        else
        {
            canceled();
        }
    }
}

bool abstract_button::next_check_state() const
{
    return !*checked;
}

void abstract_button::activate_mnemonic()
{
    auto self = item::tracking_from(this);
    force_active_focus(circle::focus_reason::shortcut);
    if (self)
    {
        activate();
    }
}

bool abstract_button::advance_check_state()
{
    const bool next = keeps_checked_on_click() || next_check_state();
    if (next == *checked)
    {
        return false;
    }
    checked = next;
    return true;
}

bool abstract_button::accepts_click_key(key_code key) const
{
    return key == key_code::space;
}

bool abstract_button::keeps_checked_on_click() const
{
    if (!checked)
    {
        return false;
    }
    if (group_)
    {
        return group_->exclusive;
    }
    return auto_exclusive;
}

void abstract_button::leave_button_group()
{
    if (auto group = group_)
    {
        group->remove_button(*this);
    }
}

void abstract_button::uncheck_auto_exclusive_siblings()
{
    if (!parent)
    {
        return;
    }
    for (auto& sibling : parent->children())
    {
        auto* button =
            sibling ? dynamic_cast<abstract_button*>(sibling.get()) : nullptr;
        if (button && button != this && button->auto_exclusive &&
            !button->group_ && button->checkable && button->checked)
        {
            button->checked = false;
        }
    }
}

void abstract_button::activate()
{
    if (!effectively_enabled())
    {
        return;
    }
    if (checkable)
    {
        auto self = item::tracking_from(this);
        if (advance_check_state() && self)
        {
            toggled();
        }
        if (!self)
        {
            return;
        }
    }
    clicked();
}

void abstract_button::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::button;
    description.name = label_text_;
    description.actions |= accessible_action::press;
    if (pressed)
    {
        description.states |= accessible_state::pressed;
    }
    if (checkable)
    {
        description.states |= accessible_state::checkable;
        description.actions |= accessible_action::toggle;
        if (checked)
        {
            description.states |= accessible_state::checked;
        }
    }
}

bool abstract_button::perform_accessibility_action(accessible_action action)
{
    if (action == accessible_action::press ||
        (action == accessible_action::toggle && checkable))
    {
        activate();
        return true;
    }
    return control::perform_accessibility_action(action);
}

} // namespace circle
