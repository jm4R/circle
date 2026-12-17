#include <circle/drag_handler.hpp>

#include <algorithm>
#include <cmath>

namespace circle {

namespace {

unit constrained(unit value, const drag_axis& axis)
{
    const auto lower = std::min(*axis.minimum, *axis.maximum);
    const auto upper = std::max(*axis.minimum, *axis.maximum);
    return std::clamp(value, lower, upper);
}

} // namespace

void drag_axis::set_active_value(unit value,
                                 const tracking_ptr<drag_handler>& owner)
{
    const auto delta = value - *active_value;
    if (delta == 0)
    {
        return;
    }
    active_value.set(value);
    if (owner)
    {
        active_value_changed(delta);
    }
}

drag_handler::drag_handler(item& parent_item) : pointer_handler{parent_item}
{
    active.value_changed().connect([this] {
        if (*active && pressed_ && !dragging_)
        {
            begin_drag();
        }
        else if (!*active)
        {
            auto self = tracking_from(this);
            const bool had_x = *x_axis.active_value != 0;
            const bool had_y = *y_axis.active_value != 0;
            x_axis.reset_active_value();
            if (!self)
            {
                return;
            }
            y_axis.reset_active_value();
            if (!self)
            {
                return;
            }
            active_translation.set(circle::point{});
            if (!self)
            {
                return;
            }
            if (had_x)
            {
                x_axis.active_value_changed(0);
            }
            if (!self)
            {
                return;
            }
            if (had_y)
            {
                y_axis.active_value_changed(0);
            }
            if (!self)
            {
                return;
            }
            pressed_ = dragging_ = false;
            pressed_button_ = mouse_button::none;
            reset_centroid();
        }
    });
    persistent_translation.value_changed().connect(
        [this] { apply_external_persistent_change(); });
}

bool drag_handler::accepts_press(const event& ev) const
{
    if (ev.pointer.type != pointer_event_type::press)
    {
        return false;
    }

    const auto button_mask = ev.pointer.buttons;
    if (ev.pointer.device != pointer_device_type::touch &&
        *accepted_buttons != mouse_buttons::none &&
        (*accepted_buttons & button_mask) == mouse_buttons::none)
    {
        return false;
    }

    if (*accepted_modifiers == any_modifier)
    {
        return true;
    }
    const auto modifiers = ev.pointer.modifiers;
    return modifiers == *accepted_modifiers;
}

circle::point drag_handler::pointer_in_target_space(circle::point scene) const
{
    const auto target_item = *target;
    const item* coordinate_space = nullptr;
    if (target_item && target_item->parent())
    {
        coordinate_space = target_item->parent().get();
    }
    else if (!target_item && parent())
    {
        coordinate_space = parent().get();
    }

    if (!coordinate_space)
    {
        return scene;
    }

    const auto local = coordinate_space->map_to_local(scene.x, scene.y);
    return {local.first, local.second};
}

bool drag_handler::target_is_descendant_of_parent() const
{
    const auto target_item = *target;
    if (!target_item || !parent() || target_item == parent())
    {
        return false;
    }

    for (auto* current = target_item->parent().get(); current;
         current = current->parent().get())
    {
        if (current == parent().get())
        {
            return true;
        }
    }
    return false;
}

bool drag_handler::should_snap() const
{
    if (!*target)
    {
        return false;
    }

    switch (*snap_mode)
    {
    case snap_mode_t::no_snap:
        return false;
    case snap_mode_t::snap_auto:
        return press_was_outside_target_ && target_is_descendant_of_parent();
    case snap_mode_t::snap_when_pressed_outside_target:
        return press_was_outside_target_;
    case snap_mode_t::snap_always:
        return true;
    }
    return false;
}

void drag_handler::begin_press(const event& ev)
{
    pressed_ = true;
    dragging_ = false;
    pressed_button_ = ev.pointer.button;
    press_scene_ = {ev.pointer.position.x, ev.pointer.position.y};
    pending_point_ = make_point(ev, press_scene_);
    remember_point(pending_point_);

    const auto target_item = *target;
    press_was_outside_target_ =
        target_item &&
        !target_item->contains_point(press_scene_.x, press_scene_.y);
    centroid.set(pending_point_);
}

void drag_handler::begin_drag()
{
    dragging_ = false;
    auto self = tracking_from(this);
    const auto activation_position =
        pointer_in_target_space(pending_point_.scene_position);
    // As in Qt Quick, the translation counts from the press, so the target
    // catches up with the pointer instead of lagging by the drag threshold.
    drag_origin_ = pointer_in_target_space(press_scene_);
    auto target_item = *target;
    target_start_ = target_item
                        ? circle::point{*target_item->x, *target_item->y}
                        : circle::point{};
    snap_translation_ = {};
    x_axis.set_active_value(0, self);
    if (!self)
    {
        return;
    }
    y_axis.set_active_value(0, self);
    if (!self)
    {
        return;
    }
    active_translation.set(circle::point{});
    if (!self)
    {
        return;
    }

    if (should_snap())
    {
        auto desired = target_start_;
        if (*x_axis.enabled)
        {
            desired.x = activation_position.x - *target_item->width / 2;
        }
        if (*y_axis.enabled)
        {
            desired.y = activation_position.y - *target_item->height / 2;
        }
        desired.x =
            *x_axis.enabled ? constrained(desired.x, x_axis) : target_start_.x;
        desired.y =
            *y_axis.enabled ? constrained(desired.y, y_axis) : target_start_.y;
        snap_translation_ = {desired.x - target_start_.x,
                             desired.y - target_start_.y};
        drag_origin_ = activation_position;
        apply_drag(pending_point_.scene_position);
        if (self)
        {
            dragging_ = true;
        }
        return;
    }
    apply_drag(pending_point_.scene_position);
    if (self)
    {
        dragging_ = true;
    }
}

void drag_handler::update_drag(const event& ev)
{
    const auto current_point = make_point(ev, press_scene_);
    pending_point_ = current_point;
    remember_point(current_point);
    auto self = tracking_from(this);
    centroid.set(current_point);
    if (self)
    {
        apply_drag(current_point.scene_position);
    }
}

void drag_handler::apply_drag(circle::point scene_position)
{
    auto self = tracking_from(this);
    const auto current = pointer_in_target_space(scene_position);
    const circle::point pointer_delta{current.x - drag_origin_.x,
                                      current.y - drag_origin_.y};
    if (dragging_)
    {
        const circle::point translation{
            *x_axis.enabled ? scene_position.x - press_scene_.x : 0.f,
            *y_axis.enabled ? scene_position.y - press_scene_.y : 0.f};
        const auto previous = *active_translation;
        const circle::point accumulated{
            constrained(persistent_translation->x + translation.x - previous.x,
                        x_axis),
            constrained(persistent_translation->y + translation.y - previous.y,
                        y_axis)};
        x_axis.set_active_value(translation.x, self);
        if (!self)
        {
            return;
        }
        y_axis.set_active_value(translation.y, self);
        if (!self)
        {
            return;
        }
        active_translation.set(translation);
        if (!self)
        {
            return;
        }
        update_persistent(accumulated);
        if (!self)
        {
            return;
        }
    }
    auto target_item = *target;
    if (!target_item)
    {
        return;
    }
    auto desired = target_start_;
    if (*x_axis.enabled)
    {
        desired.x = constrained(
            desired.x + snap_translation_.x + pointer_delta.x, x_axis);
    }
    if (*y_axis.enabled)
    {
        desired.y = constrained(
            desired.y + snap_translation_.y + pointer_delta.y, y_axis);
    }
    target_item->x = desired.x;
    if (!self || !target_item)
    {
        return;
    }
    target_item->y = desired.y;
    if (self && parent())
    {
        auto point = *centroid;
        const auto local = parent()->map_to_local(point.scene_position.x,
                                                  point.scene_position.y);
        point.position = {local.first, local.second};
        pending_point_ = point;
        remember_point(point);
        centroid.set(point);
    }
}

void drag_handler::finish_drag(const event& ev)
{
    auto self = tracking_from(this);
    if (dragging_ && !(pending_point_.scene_position == ev.pointer.position))
    {
        update_drag(ev);
        if (!self)
        {
            return;
        }
    }
    pressed_ = false;
    dragging_ = false;
    pressed_button_ = mouse_button::none;
    reset_centroid();
}

void drag_handler::update_persistent(circle::point value)
{
    auto self = tracking_from(this);
    changing_persistent_ = true;
    persistent_translation = value;
    if (self)
    {
        changing_persistent_ = false;
    }
}

void drag_handler::apply_external_persistent_change()
{
    if (changing_persistent_)
    {
        return;
    }
    const auto value = *persistent_translation;
    const circle::point bounded{constrained(value.x, x_axis),
                                constrained(value.y, y_axis)};
    if (!(value == bounded))
    {
        update_persistent(bounded);
    }
}

void drag_handler::reset_centroid()
{
    pending_point_ = {};
    centroid.set(handler_point{});
}

pointer_handler::event_result
    drag_handler::handle_pointer_event(const event& ev, const handler_point&)
{
    switch (ev.pointer.type)
    {
    case pointer_event_type::press:
        if (!accepts_press(ev))
        {
            return event_result::ignore;
        }
        begin_press(ev);
        return event_result::grab_passive;

    case pointer_event_type::move:
    {
        if (!pressed_)
        {
            return event_result::release;
        }

        pending_point_ = make_point(ev, press_scene_);
        remember_point(pending_point_);
        auto self = tracking_from(this);
        centroid.set(pending_point_);
        if (!self)
        {
            return event_result::release;
        }
        if (*active)
        {
            update_drag(ev);
            return event_result::grab_exclusive;
        }

        auto dx = pending_point_.scene_position.x - press_scene_.x;
        auto dy = pending_point_.scene_position.y - press_scene_.y;
        if (!*x_axis.enabled)
        {
            if (std::abs(dx) > std::abs(dy))
            {
                dy = 0;
            }
            dx = 0;
        }
        if (!*y_axis.enabled)
        {
            if (std::abs(dy) > std::abs(dx))
            {
                dx = 0;
            }
            dy = 0;
        }
        if (std::max(std::abs(dx), std::abs(dy)) <=
            std::max(0, *drag_threshold))
        {
            return event_result::grab_passive;
        }
        return event_result::grab_exclusive;
    }

    case pointer_event_type::release:
        if (!pressed_)
        {
            return event_result::release;
        }
        // Releasing another held button leaves this gesture running.
        if (ev.pointer.button != pressed_button_)
        {
            return event_result::ignore;
        }
        finish_drag(ev);
        return event_result::release;

    default:
        return event_result::ignore;
    }
}

void drag_handler::handle_grab_canceled(const handler_point&)
{
    pressed_ = false;
    dragging_ = false;
    pressed_button_ = mouse_button::none;
    reset_centroid();
}

} // namespace circle
