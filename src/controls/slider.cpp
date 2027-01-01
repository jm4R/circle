#include "private/accessible_value.hpp"
#include <circle/accessibility.hpp>
#include <circle/controls/slider.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
#include <cmath>

namespace circle {

namespace {
struct slider_pointer : attached_object
{
    bool active{};
    pointer_device_type device{};
    std::uint64_t id{};
    point press;
    bool dragging{};
};
} // namespace

slider::slider()
{
    focus_policy = circle::focus_policy::strong_focus;
    auto range_changed = [this] {
        clamp_value();
        update_position();
        redraw();
    };
    from.value_changed() += range_changed;
    to.value_changed() += range_changed;
    value.value_changed() += range_changed;
    step_size.value_changed() += [this] { redraw(); };
    orientation.value_changed() += [this] {
        update_position();
        update_implicit_size();
        redraw();
    };
    key_pressed.connect_own([this](key_event& ev) {
        if (!active_focus || !*enabled)
        {
            return;
        }
        // Like QQuickSlider, only the arrows along the orientation step.
        const bool vertical = *orientation == circle::orientation::vertical;
        const auto increase_key = vertical ? key_code::up : key_code::right;
        const auto decrease_key = vertical ? key_code::down : key_code::left;
        if (ev.key != increase_key && ev.key != decrease_key)
        {
            return;
        }
        ev.accepted = true;
        auto self = tracking_from(this);
        pressed_ = true;
        if (self)
        {
            adjust(ev.key == increase_key ? 1 : -1);
        }
    });
    key_released.connect_own([this](key_event&) {
        if (active_focus)
        {
            pressed_ = false;
        }
    });
    update_position();
    update_implicit_size();
}

unit slider::bounded(unit candidate) const
{
    return std::clamp(candidate, std::min(*from, *to), std::max(*from, *to));
}

unit slider::snapped(unit candidate) const
{
    const unit step = std::abs(*step_size);
    if (step <= 0)
    {
        return bounded(candidate);
    }
    return bounded(*from + std::round((candidate - *from) / step) * step);
}

void slider::clamp_value()
{
    if (clamping_)
    {
        return;
    }
    const auto limited = bounded(*value);
    if (limited != *value)
    {
        clamping_ = true;
        value.set_current_value(limited);
        clamping_ = false;
    }
}

void slider::update_position()
{
    set_position_from_value(*value);
}

void slider::set_position_from_value(unit candidate)
{
    const unit span = *to - *from;
    const unit ratio =
        span == 0 ? unit{0}
                  : std::clamp((candidate - *from) / span, unit{0}, unit{1});
    auto self = tracking_from(this);
    position.set(ratio);
    if (self && *position == ratio)
    {
        visual_position.set(
            orientation == circle::orientation::vertical ? 1 - ratio : ratio);
    }
}

void slider::set_from_local(float x, float y, bool released)
{
    const auto palette = resolved_theme();
    const float thumb = palette.slider_thumb_size;
    const float length =
        orientation == circle::orientation::horizontal ? *width : *height;
    const float available = std::max(0.0f, length - thumb);
    float ratio{};
    if (available > 0)
    {
        const float local =
            orientation == circle::orientation::horizontal ? x : y;
        ratio = std::clamp((local - thumb * 0.5f) / available, 0.0f, 1.0f);
        if (orientation == circle::orientation::vertical)
        {
            ratio = 1.0f - ratio;
        }
    }
    const unit candidate = *from + (*to - *from) * ratio;
    const bool snap =
        snap_mode == snap_always || (released && snap_mode == snap_on_release);
    const unit updated = snap ? snapped(candidate) : bounded(candidate);
    auto self = tracking_from(this);
    const auto previous = *position;
    if ((live || released) && updated != *value)
    {
        value.set_current_value(updated);
    }
    else
    {
        set_position_from_value(updated);
    }
    if (self && *position != previous)
    {
        redraw();
        moved();
    }
}

void slider::adjust(int steps)
{
    // QQuickSlider::increase()/decrease(): stepSize in value units (0.1 when
    // zero), clamped to the range but not snapped.
    const unit step = *step_size != 0 ? *step_size : unit{0.1f};
    const unit updated = bounded(*value + step * static_cast<unit>(steps));
    if (updated != *value)
    {
        value.set_current_value(updated);
        moved();
    }
}

void slider::on_event(event& ev)
{
    control::on_event(ev);
    if (ev.type == event_type::wheel && wheel_enabled && *enabled)
    {
        // Like QQuickSlider, use the dominant axis of a diagonal gesture.
        const auto [x, y] = ev.wheel.angle_delta;
        const auto steps = std::abs(x) > std::abs(y) ? x : y;
        const unit step = *step_size != 0 ? *step_size : unit{0.1f};
        const unit updated = bounded(*value + step * steps);
        if (updated != *value)
        {
            value.set_current_value(updated);
            moved();
        }
        ev.wheel.accepted = true;
        return;
    }
    if (ev.type != event_type::pointer || !*enabled)
    {
        return;
    }

    const auto type = ev.pointer.type;
    const auto& pointer = ev.pointer;
    auto* drag = find_attached<slider_pointer>();
    if (type == pointer_event_type::press &&
        pointer.button == mouse_button::left && pointer.accepted)
    {
        drag = &attached<slider_pointer>();
        drag->active = true;
        drag->device = pointer.device;
        drag->id = pointer.id;
    }
    else if (!drag || !drag->active || drag->device != pointer.device ||
             drag->id != pointer.id)
    {
        return;
    }
    else if (type == pointer_event_type::release &&
             pointer.button == mouse_button::left)
    {
        drag->active = false;
    }
    else if (type != pointer_event_type::move)
    {
        return;
    }

    const auto [x, y] = map_to_local(pointer.position.x, pointer.position.y);
    if (pointer.device == pointer_device_type::touch && drag->active)
    {
        if (type == pointer_event_type::press)
        {
            drag->press = {x, y};
            drag->dragging = false;
            return;
        }
        if (!drag->dragging)
        {
            constexpr unit drag_threshold = 10;
            const unit delta = *orientation == circle::orientation::horizontal
                                   ? x - drag->press.x
                                   : y - drag->press.y;
            if (std::abs(delta) <= drag_threshold)
            {
                return;
            }
            drag->dragging = true;
        }
    }
    set_from_local(x, y, type == pointer_event_type::release);
}

void slider::cancel_pointer_state()
{
    if (auto* drag = find_attached<slider_pointer>())
    {
        drag->active = false;
    }
    auto self = tracking_from(this);
    control::cancel_pointer_state();
    if (self)
    {
        redraw();
        update_position();
    }
}

void slider::update_implicit_size()
{
    const auto palette = resolved_theme();
    if (orientation == circle::orientation::horizontal)
    {
        implicit_width = 160;
        implicit_height = palette.slider_thumb_size;
    }
    else
    {
        implicit_width = palette.slider_thumb_size;
        implicit_height = 160;
    }
}

void slider::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const float thumb = palette.slider_thumb_size;
    const float track = palette.slider_track_thickness;
    const float ratio = *position;
    const bool active = *enabled;
    const color accent = active ? palette.accent : palette.foreground_disabled;

    if (orientation == circle::orientation::horizontal)
    {
        const float cy = *height * 0.5f;
        const float start = thumb * 0.5f;
        const float available =
            std::max(0.0f, static_cast<float>(*width) - thumb);
        const float center = start + available * ratio;
        detail::fill_rounded_rect(ctx, start, cy - track * 0.5f, available,
                                  track, track * 0.5f, palette.border);
        detail::fill_rounded_rect(ctx, start, cy - track * 0.5f, center - start,
                                  track, track * 0.5f, accent);
        detail::fill_rounded_rect(ctx, center - thumb * 0.5f, cy - thumb * 0.5f,
                                  thumb, thumb, thumb * 0.5f,
                                  pressed ? palette.accent_hovered : accent);
        if (visual_focus && active)
        {
            detail::stroke_rounded_rect(ctx, center - thumb * 0.5f,
                                        cy - thumb * 0.5f, thumb, thumb,
                                        thumb * 0.5f, 2, palette.focus);
        }
    }
    else
    {
        const float cx = *width * 0.5f;
        const float start = thumb * 0.5f;
        const float available =
            std::max(0.0f, static_cast<float>(*height) - thumb);
        const float center = start + available * (1.0f - ratio);
        detail::fill_rounded_rect(ctx, cx - track * 0.5f, start, track,
                                  available, track * 0.5f, palette.border);
        detail::fill_rounded_rect(ctx, cx - track * 0.5f, center, track,
                                  start + available - center, track * 0.5f,
                                  accent);
        detail::fill_rounded_rect(ctx, cx - thumb * 0.5f, center - thumb * 0.5f,
                                  thumb, thumb, thumb * 0.5f,
                                  pressed ? palette.accent_hovered : accent);
        if (visual_focus && active)
        {
            detail::stroke_rounded_rect(ctx, cx - thumb * 0.5f,
                                        center - thumb * 0.5f, thumb, thumb,
                                        thumb * 0.5f, 2, palette.focus);
        }
    }
}

void slider::increase()
{
    const unit step = *step_size == 0 ? unit{0.1f} : *step_size;
    value.set_current_value(bounded(*value + step));
}

void slider::decrease()
{
    const unit step = *step_size == 0 ? unit{0.1f} : *step_size;
    value.set_current_value(bounded(*value - step));
}

void slider::describe_accessibility(accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::slider;
    description.value = detail::accessible_number(*value);
    description.range = {std::min(*from, *to), std::max(*from, *to), *value};
    description.actions |=
        accessible_action::increase | accessible_action::decrease;
    if (pressed)
    {
        description.states |= accessible_state::pressed;
    }
}

bool slider::perform_accessibility_action(accessible_action action)
{
    if (action == accessible_action::increase ||
        action == accessible_action::decrease)
    {
        adjust(action == accessible_action::increase ? 1 : -1);
        return true;
    }
    return control::perform_accessibility_action(action);
}

} // namespace circle
