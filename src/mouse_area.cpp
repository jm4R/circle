#include <algorithm>
#include <circle/drag_handler.hpp>
#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>
#include <cmath>

#include <private/gfx.hpp>

namespace circle {
namespace {
void notify_state(property<bool>& state)
{
    // The private writer owns this mutable signal and defers its emission.
    const_cast<signal<property<bool>&>&>(state.value_changed())(state);
}
} // namespace

mouse_area::mouse_area() : filter_drag_{make_ptr<drag_handler>(*this)}
{
    hover_enabled.value_changed() += [this](bool value) {
        redraw();
        if (!value && !pressed && contains_mouse)
        {
            on_hover(false);
        }
    };
    enabled.value_changed() += [this] { redraw(); };
    filter_drag_->enabled =
        BIND((enabled, enabled_value), (drag.filter_children, filter),
             (drag.target, target), enabled_value && filter && bool(target));
    filter_drag_->target = BIND_EQ(drag.target);
    filter_drag_->drag_threshold =
        BIND((drag.threshold, threshold), static_cast<int>(threshold));
    filter_drag_->x_axis.enabled =
        BIND((drag.axis, axis), axis != mouse_area_drag::y_axis);
    filter_drag_->y_axis.enabled =
        BIND((drag.axis, axis), axis != mouse_area_drag::x_axis);
    filter_drag_->x_axis.minimum = BIND_EQ(drag.minimum_x);
    filter_drag_->x_axis.maximum = BIND_EQ(drag.maximum_x);
    filter_drag_->y_axis.minimum = BIND_EQ(drag.minimum_y);
    filter_drag_->y_axis.maximum = BIND_EQ(drag.maximum_y);
    filter_drag_->active.value_changed() += [this](bool active) {
        if (drag.filter_children)
        {
            drag.active.set(active);
        }
    };
}

mouse_area::~mouse_area() = default;

void mouse_area::start_hold_timer()
{
    auto* owner = scene() ? &scene()->runtime_service() : runtime::current();
    if (!owner)
    {
        return;
    }
    hold_timer_ = make_ptr<timer>(*owner);
    hold_timer_->interval =
        static_cast<unsigned>(std::max(1, *press_and_hold_interval));
    hold_timer_->triggered += [this] {
        if (pressed && contains_mouse && !dragged_ && !double_click_)
        {
            last_mouse_.was_held = true;
            auto mouse = last_mouse_;
            mouse.accepted = press_and_hold.connected();
            auto self = item::tracking_from(this);
            press_and_hold(mouse);
            if (self)
            {
                self->held_ = mouse.accepted;
            }
        }
    };
    hold_timer_->restart();
}

point mouse_area::drag_position(point scene) const
{
    const auto target = *drag.target;
    if (target && target->parent())
    {
        const auto local = target->parent()->map_to_local(scene.x, scene.y);
        const auto position =
            target->parent()->to_children_space(local.first, local.second);
        return {position.first, position.second};
    }
    return scene;
}

void mouse_area::update_drag(const pointer_event& pointer)
{
    auto target = *drag.target;
    if (!pressed || !target || drag.filter_children)
    {
        return;
    }
    const auto position = drag_position(pointer.position);
    if (!drag.active)
    {
        if (std::hypot(pointer.position.x - press_position_.x,
                       pointer.position.y - press_position_.y) <
            std::max(0.f, *drag.threshold))
        {
            return;
        }
        dragged_ = true;
        drag.active.set(true);
        if (hold_timer_)
        {
            hold_timer_->stop();
        }
        if (drag.smoothed)
        {
            press_position_ = pointer.position;
            target_start_ = {*target->x, *target->y};
            return;
        }
    }
    const auto initial = drag_position(press_position_);
    if (drag.axis != mouse_area_drag::y_axis && !target->anchors.overrides_x())
    {
        target->x = std::clamp(target_start_.x + position.x - initial.x,
                               *drag.minimum_x,
                               std::max(*drag.minimum_x, *drag.maximum_x));
    }
    if (drag.axis != mouse_area_drag::x_axis && !target->anchors.overrides_y())
    {
        target->y = std::clamp(target_start_.y + position.y - initial.y,
                               *drag.minimum_y,
                               std::max(*drag.minimum_y, *drag.maximum_y));
    }
}

bool mouse_area::is_mouse_target() const
{
    if (!enabled)
    {
        return false;
    }
    // As in Qt Quick, a disabled ancestor disables the whole subtree.
    for (const item* current = this; current; current = current->parent().get())
    {
        if (!current->enabled)
        {
            return false;
        }
    }
    return true;
}

bool mouse_area::is_hover_target() const
{
    return hover_enabled && is_mouse_target();
}

void mouse_area::on_hover(bool inside)
{
    auto self = item::tracking_from(this);
    const bool was_inside = *contains_mouse;
    contains_mouse.set(inside);
    if (!self)
    {
        return;
    }
    contains_press_ = contains_mouse && pressed;
    if (self && was_inside != *contains_mouse)
    {
        if (contains_mouse)
        {
            entered();
        }
        else
        {
            exited();
        }
    }
}

void mouse_area::cancel_pointer_state()
{
    auto self = item::tracking_from(this);
    const auto generation = ++pointer_generation_;
    const bool was_pressed = *pressed || press_inside_;
    if (hold_timer_)
    {
        hold_timer_->stop();
        hold_timer_ = nullptr;
    }
    contains_mouse.set(false);
    if (!self || self->pointer_generation_ != generation)
    {
        return;
    }
    pressed_ = false;
    if (!self || self->pointer_generation_ != generation)
    {
        return;
    }
    contains_press_ = false;
    if (!self || self->pointer_generation_ != generation)
    {
        return;
    }
    press_inside_ = false;
    pressed_buttons_ = mouse_buttons::none;
    drag.active.set(false);
    if (self && self->pointer_generation_ == generation && was_pressed)
    {
        canceled();
    }
}

void mouse_area::on_event(event& ev)
{
    if (!is_mouse_target() && (ev.type != event_type::pointer || !pressed))
    {
        return;
    }

    if (ev.type == event_type::wheel)
    {
        if (!wheel.connected())
        {
            return;
        }
        auto value = ev.wheel;
        const auto local = map_to_local(value.position.x, value.position.y);
        value.position = {local.first, local.second};
        value.accepted = true;
        wheel(value);
        ev.wheel.accepted = value.accepted;
        return;
    }
    if (ev.type != event_type::pointer)
    {
        return;
    }
    if (ev.pointer.type == pointer_event_type::cancel)
    {
        cancel_pointer_state();
        return;
    }
    const auto local =
        map_to_local(ev.pointer.position.x, ev.pointer.position.y);
    mouse_event mouse;
    mouse.x = local.first;
    mouse.y = local.second;
    mouse.button = ev.pointer.button;
    mouse.buttons = ev.pointer.buttons;
    mouse.modifiers = ev.pointer.modifiers;
    mouse.was_held = pressed && last_mouse_.was_held;
    last_mouse_ = mouse;

    const auto update_contains = [this, &ev] {
        auto self = item::tracking_from(this);
        const auto generation = pointer_generation_;
        const bool was_inside = *contains_mouse;
        const auto x = ev.pointer.position.x;
        const auto y = ev.pointer.position.y;
        contains_mouse.set(contains_point(x, y));
        if (!self || self->pointer_generation_ != generation)
        {
            return false;
        }
        for (auto* ancestor = parent().get(); ancestor;
             ancestor = ancestor->parent().get())
        {
            if (ancestor->clip && !ancestor->contains_point(x, y))
            {
                contains_mouse.set(false);
                if (!self || self->pointer_generation_ != generation)
                {
                    return false;
                }
                break;
            }
        }
        if (*contains_mouse != was_inside)
        {
            if (contains_mouse)
            {
                entered();
            }
            else
            {
                exited();
            }
        }
        return self && self->pointer_generation_ == generation;
    };

    if (ev.pointer.type == pointer_event_type::move)
    {
        if (!hover_enabled && !pressed)
        {
            return;
        }
        if (!update_contains())
        {
            return;
        }
        auto self = item::tracking_from(this);
        const auto generation = pointer_generation_;
        contains_press_ = contains_mouse && pressed;
        if (!self || self->pointer_generation_ != generation)
        {
            return;
        }
        update_drag(ev.pointer);
        if (self && self->pointer_generation_ == generation)
        {
            position_changed(mouse);
        }
    }
    else if (ev.pointer.type == pointer_event_type::press)
    {
        if (!is_mouse_target())
        {
            return;
        }
        const auto button_flag = static_cast<mouse_buttons>(
            ev.pointer.button == mouse_button{}
                ? 0u
                : 1u << (static_cast<unsigned>(ev.pointer.button) - 1));
        if ((button_flag & *accepted_buttons) == mouse_buttons::none)
        {
            return;
        }
        if (!update_contains())
        {
            return;
        }
        if (!contains_mouse)
        {
            return;
        }
        double_click_ = false;
        held_ = false;
        auto self = item::tracking_from(this);
        const auto generation = ++pointer_generation_;
        const bool was_pressed = *pressed;
        const bool was_inside = *contains_press;
        press_inside_ = true;
        // Keep an accepted press consumed if its handler removes the target.
        ev.pointer.accepted = true;
        pressed_buttons_ |= button_flag;
        {
            // Qt updates the getters before pressed(mouse), then notifies
            // bindings after the handler has accepted or rejected it.
            signal_blocker pressed_notification{pressed_.value_changed()};
            signal_blocker inside_notification{contains_press_.value_changed()};
            pressed_ = true;
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
            contains_press_ = true;
        }
        if (!self || self->pointer_generation_ != generation)
        {
            return;
        }
        pressed_changed(mouse);
        ev.pointer.accepted = mouse.accepted;
        if (!self || self->pointer_generation_ != generation)
        {
            return;
        }
        if (!mouse.accepted)
        {
            press_inside_ = false;
            pressed_buttons_ = mouse_buttons::none;
            {
                signal_blocker pressed_notification{pressed_.value_changed()};
                signal_blocker inside_notification{
                    contains_press_.value_changed()};
                pressed_ = false;
                if (!self || self->pointer_generation_ != generation)
                {
                    return;
                }
                contains_press_ = false;
            }
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
            drag.active.set(false);
            if (hold_timer_)
            {
                hold_timer_->stop();
            }
            if (!hover_enabled && contains_mouse)
            {
                on_hover(false);
            }
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
            notify_state(pressed_);
            if (self && self->pointer_generation_ == generation)
            {
                notify_state(contains_press_);
            }
            return;
        }
        if (ev.pointer.click_count == 2)
        {
            mouse.is_click = true;
            mouse.accepted = double_clicked.connected();
            double_clicked(mouse);
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
            double_click_ = mouse.accepted;
            mouse.accepted = true;
            mouse.is_click = false;
        }
        if (!was_pressed)
        {
            notify_state(pressed_);
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
        }
        if (!was_inside)
        {
            notify_state(contains_press_);
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
        }
        ev.pointer.accepted = true;
        dragged_ = false;
        press_position_ = ev.pointer.position;
        if (const auto target = *drag.target)
        {
            target_start_ = {*target->x, *target->y};
        }
        last_mouse_ = mouse;
        start_hold_timer();
    }
    else if (ev.pointer.type == pointer_event_type::release)
    {
        const auto button_flag = static_cast<mouse_buttons>(
            ev.pointer.button == mouse_button{}
                ? 0u
                : 1u << (static_cast<unsigned>(ev.pointer.button) - 1));
        if ((pressed_buttons_ & button_flag) == mouse_buttons::none)
        {
            return;
        }
        pressed_buttons_ =
            static_cast<mouse_buttons>(static_cast<unsigned>(pressed_buttons_) &
                                       ~static_cast<unsigned>(button_flag));
        const bool still_pressed = pressed_buttons_ != mouse_buttons::none;
        press_inside_ = still_pressed;
        if (!update_contains())
        {
            return;
        }
        if (!still_pressed && hold_timer_)
        {
            hold_timer_->stop();
        }
        auto self = item::tracking_from(this);
        const auto generation = pointer_generation_;
        const bool was_pressed = *pressed;
        const bool was_inside = *contains_press;
        {
            // released(mouse) observes the new state before its change
            // notifications; drag remains active until after clicked.
            signal_blocker pressed_notification{pressed_.value_changed()};
            signal_blocker inside_notification{contains_press_.value_changed()};
            pressed_ = still_pressed;
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
            contains_press_ = contains_mouse && still_pressed;
        }
        if (!self || self->pointer_generation_ != generation)
        {
            return;
        }
        released(mouse);
        if (!self || self->pointer_generation_ != generation)
        {
            return;
        }
        if (was_pressed != *pressed)
        {
            notify_state(pressed_);
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
        }
        if (was_inside != *contains_press)
        {
            notify_state(contains_press_);
            if (!self || self->pointer_generation_ != generation)
            {
                return;
            }
        }
        if (contains_mouse && !dragged_ && !double_click_ && !held_)
        {
            mouse.is_click = true;
            clicked(mouse);
        }
        if (!self || self->pointer_generation_ != generation)
        {
            return;
        }
        double_click_ = false;
        if (!still_pressed)
        {
            drag.active.set(false);
            if (!hover_enabled && contains_mouse)
            {
                on_hover(false);
            }
        }
    }
}

} // namespace circle
