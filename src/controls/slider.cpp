#include "private/accessible_value.hpp"
#include <circle/accessibility.hpp>
#include <circle/controls/slider.hpp>

#include "private/control_paint.hpp"


#include <algorithm>
#include <cmath>

namespace circle {

namespace {
struct slider_touch : attached_object
{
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
        if (!active_focus || !effectively_enabled())
            return;
        // Like QQuickSlider, only the arrows along the orientation step.
        const bool vertical = *orientation == slider::vertical;
        switch (ev.key)
        {
        case key_code::left:
        case key_code::right:
            if (vertical)
            {
                return;
            }
            adjust(ev.key == key_code::right ? 1 : -1);
            break;
        case key_code::up:
        case key_code::down:
            if (!vertical)
            {
                return;
            }
            adjust(ev.key == key_code::up ? 1 : -1);
            break;
        default:
            return;
        }
        ev.accepted = true;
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
        return bounded(candidate);
    return bounded(*from + std::round((candidate - *from) / step) * step);
}

void slider::clamp_value()
{
    if (clamping_)
        return;
    const auto limited = bounded(*value);
    if (limited != *value)
    {
        clamping_ = true;
        value = limited;
        clamping_ = false;
    }
}

void slider::update_position()
{
    const unit span = *to - *from;
    const unit ratio =
        span == 0 ? unit{0}
                  : std::clamp((*value - *from) / span, unit{0}, unit{1});
    position_ = ratio;
    visual_position_ = orientation == vertical ? 1 - ratio : ratio;
}

void slider::set_from_local(float x, float y, bool notify)
{
    const auto palette = resolved_theme();
    const float thumb = palette.slider_thumb_size;
    const float length = orientation == horizontal ? *width : *height;
    const float available = std::max(0.0f, length - thumb);
    float ratio{};
    if (available > 0)
    {
        const float local = orientation == horizontal ? x : y;
        ratio = std::clamp((local - thumb * 0.5f) / available, 0.0f, 1.0f);
        if (orientation == vertical)
            ratio = 1.0f - ratio;
    }
    const unit candidate = *from + (*to - *from) * ratio;
    const unit updated = snapped(candidate);
    if (updated != *value)
    {
        value = updated;
        if (notify)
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
        value = updated;
        moved();
    }
}

void slider::on_event(event& ev)
{
    const bool was_pressed = *pressed;
    control::on_event(ev);
    if (ev.type == event_type::wheel && wheel_enabled && effectively_enabled())
    {
        // Like QQuickSlider, use the dominant axis of a diagonal gesture.
        const auto [x, y] = ev.wheel.angle_delta;
        const auto steps = std::abs(x) > std::abs(y) ? x : y;
        const unit step = *step_size != 0 ? *step_size : unit{0.1f};
        const unit updated = bounded(*value + step * steps);
        if (updated != *value)
        {
            value = updated;
            moved();
        }
        ev.wheel.accepted = true;
        return;
    }
    if (ev.type != event_type::pointer || !effectively_enabled())
    {
        return;
    }

    const auto type = ev.pointer.type;
    const bool release = type == pointer_event_type::release && was_pressed;
    const bool press_or_move = pressed && (type == pointer_event_type::press ||
                                           type == pointer_event_type::move);
    if (!release && !press_or_move)
    {
        return;
    }

    const auto [x, y] =
        map_to_local(ev.pointer.position.x, ev.pointer.position.y);
    if (ev.pointer.device == pointer_device_type::touch && !release)
    {
        auto& touch = attached<slider_touch>();
        if (type == pointer_event_type::press)
        {
            touch.press = {x, y};
            touch.dragging = false;
            return;
        }
        if (!touch.dragging)
        {
            constexpr unit drag_threshold = 10;
            const unit delta = *orientation == horizontal ? x - touch.press.x
                                                          : y - touch.press.y;
            if (std::abs(delta) <= drag_threshold)
            {
                return;
            }
            touch.dragging = true;
        }
    }
    set_from_local(x, y, true);
}

void slider::update_implicit_size()
{
    const auto palette = resolved_theme();
    if (orientation == horizontal)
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
    const bool active = effectively_enabled();
    const color accent = active ? palette.accent : palette.foreground_disabled;

    if (orientation == horizontal)
    {
        const float cy = *height * 0.5f;
        const float start = thumb * 0.5f;
        const float available = std::max(0.0f, static_cast<float>(*width) - thumb);
        const float center = start + available * ratio;
        detail::fill_rounded_rect(ctx, start, cy - track * 0.5f, available,
                                  track, track * 0.5f, palette.border);
        detail::fill_rounded_rect(ctx, start, cy - track * 0.5f,
                                  center - start, track, track * 0.5f, accent);
        detail::fill_rounded_rect(ctx, center - thumb * 0.5f,
                                  cy - thumb * 0.5f, thumb, thumb,
                                  thumb * 0.5f,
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
        const float available = std::max(0.0f, static_cast<float>(*height) - thumb);
        const float center = start + available * (1.0f - ratio);
        detail::fill_rounded_rect(ctx, cx - track * 0.5f, start, track,
                                  available, track * 0.5f, palette.border);
        detail::fill_rounded_rect(ctx, cx - track * 0.5f, center, track,
                                  start + available - center,
                                  track * 0.5f, accent);
        detail::fill_rounded_rect(ctx, cx - thumb * 0.5f,
                                  center - thumb * 0.5f, thumb, thumb,
                                  thumb * 0.5f,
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
    value = bounded(*value + step);
}

void slider::decrease()
{
    const unit step = *step_size == 0 ? unit{0.1f} : *step_size;
    value = bounded(*value - step);
}

void slider::describe_accessibility(accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::slider;
    description.value = detail::accessible_number(*value);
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
