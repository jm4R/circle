#include "private/accessible_value.hpp"
#include <circle/accessibility.hpp>
#include <circle/controls/dial.hpp>

#include "private/control_paint.hpp"
#include "private/text_layout.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRect.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace circle {

dial::dial()
{
    focus_policy = circle::focus_policy::tab_focus;
    const auto follow = [this] {
        clamp_value();
        update_position();
    };
    from.value_changed() += follow;
    to.value_changed() += follow;
    value.value_changed() += follow;
    start_angle.value_changed() += [this] { update_position(); };
    end_angle.value_changed() += [this] { update_position(); };
    redraw_on(position, angle, start_angle, end_angle);
    key_pressed.connect_own([this](key_event& ev) {
        if (!active_focus || !*enabled)
        {
            return;
        }
        const unit step = *step_size != 0 ? *step_size : unit{0.1f};
        switch (ev.key)
        {
        case key_code::left:
        case key_code::down:
            step_to(*value - step);
            break;
        case key_code::right:
        case key_code::up:
            step_to(*value + step);
            break;
        case key_code::home:
            step_to(*from);
            break;
        case key_code::end:
            step_to(*to);
            break;
        default:
            return;
        }
        ev.accepted = true;
    });
    update_implicit_size();
}

void dial::update_implicit_size()
{
    implicit_width = implicit_height = 184;
}

unit dial::bounded(unit candidate) const
{
    return std::clamp(candidate, std::min(*from, *to), std::max(*from, *to));
}

unit dial::value_at(unit place) const
{
    return *from + (*to - *from) * place;
}

void dial::clamp_value()
{
    if (!clamping_ && bounded(*value) != *value)
    {
        clamping_ = true;
        value.set_current_value(bounded(*value));
        clamping_ = false;
    }
}

void dial::show_position(unit place)
{
    const auto self = item::tracking_from(this);
    position.set(place);
    if (self)
    {
        angle.set(*start_angle + *position * (*end_angle - *start_angle));
    }
}

void dial::update_position()
{
    const unit span = *to - *from;
    show_position(span == 0
                      ? unit{0}
                      : std::clamp((*value - *from) / span, unit{0}, unit{1}));
}

void dial::step_to(unit candidate)
{
    const auto self = item::tracking_from(this);
    candidate = bounded(candidate);
    if (candidate == *value)
    {
        return;
    }
    value.set_current_value(candidate);
    if (self)
    {
        moved();
    }
}

void dial::increase()
{
    value.set_current_value(
        bounded(*value + (*step_size != 0 ? *step_size : unit{0.1f})));
}

void dial::decrease()
{
    value.set_current_value(
        bounded(*value - (*step_size != 0 ? *step_size : unit{0.1f})));
}

void dial::drag_to(point local, bool released)
{
    const auto self = item::tracking_from(this);
    const unit before = *position;
    unit place{};
    if (input_mode == circular)
    {
        constexpr unit degrees = 180 / std::numbers::pi_v<unit>;
        const unit towards =
            std::atan2(local.x - *width / 2, *height / 2 - local.y) * degrees;
        const unit range = *end_angle - *start_angle;
        place = range == 0 ? unit{0} : (towards - *start_angle) / range;
        place = std::clamp(place, unit{0}, unit{1});
        // A jump over the gap between the ends.
        constexpr unit large_change = 0.5f;
        if (std::abs(place - before) > large_change)
        {
            if (wrap)
            {
                wrapped(before > place ? clockwise : counter_clockwise);
                if (!self)
                {
                    return;
                }
            }
            else
            {
                place = before >= large_change ? 1 : 0;
            }
        }
    }
    else
    {
        // As in Qt, twice the size of the dial covers the whole range.
        const unit distance =
            input_mode == horizontal
                ? (local.x - press_.x) / std::max(unit{1}, *width)
                : (press_.y - local.y) / std::max(unit{1}, *height);
        place = std::clamp(press_position_ + distance / 2, unit{0}, unit{1});
    }

    const unit step = std::abs(*step_size);
    const unit span = std::abs(*to - *from);
    if (step > 0 && span > 0 &&
        (snap_mode == snap_always ||
         (released && snap_mode == snap_on_release)))
    {
        place = std::clamp(std::round(place * span / step) * step / span,
                           unit{0}, unit{1});
    }
    if (live || released)
    {
        value.set_current_value(bounded(value_at(place)));
    }
    else
    {
        show_position(place);
    }
    if (self && *position != before)
    {
        moved();
    }
}

void dial::on_event(event& ev)
{
    const auto self = item::tracking_from(this);
    control::on_event(ev);
    if (!self || !*enabled)
    {
        return;
    }
    if (ev.type == event_type::wheel)
    {
        if (wheel_enabled)
        {
            const auto [x, y] = ev.wheel.angle_delta;
            const unit steps = std::abs(x) > std::abs(y) ? x : y;
            step_to(*value +
                    steps * (*step_size != 0 ? *step_size : unit{0.1f}));
            ev.wheel.accepted = true;
        }
        return;
    }
    if (ev.type != event_type::pointer)
    {
        return;
    }
    const auto [x, y] =
        map_to_local(ev.pointer.position.x, ev.pointer.position.y);
    const bool left = ev.pointer.button == mouse_button::left;
    if (ev.pointer.type == pointer_event_type::press && left &&
        ev.pointer.accepted)
    {
        dragging_ = true;
        press_ = {x, y};
        press_position_ = *position;
        drag_to({x, y}, false);
    }
    else if (ev.pointer.type == pointer_event_type::move && dragging_)
    {
        drag_to({x, y}, false);
    }
    else if (ev.pointer.type == pointer_event_type::release && left &&
             dragging_)
    {
        dragging_ = false;
        drag_to({x, y}, true);
    }
}

void dial::cancel_pointer_state()
{
    const auto self = item::tracking_from(this);
    dragging_ = false;
    control::cancel_pointer_state();
    if (self)
    {
        update_position();
    }
}

void dial::draw(gfx::context ctx)
{
    if (!ctx.canvas)
    {
        return;
    }
    const auto palette = resolved_theme();
    const unit track = palette.slider_track_thickness;
    const unit thumb = palette.slider_thumb_size;
    const unit radius = (std::min(*width, *height) - thumb) / 2;
    if (radius <= 0)
    {
        return;
    }
    const point center{*width / 2, *height / 2};
    const auto accent = *enabled ? palette.accent : palette.foreground_disabled;
    const auto oval = SkRect::MakeLTRB(center.x - radius, center.y - radius,
                                       center.x + radius, center.y + radius);
    const auto draw_arc = [&](unit end, color ink) {
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeWidth(track);
        paint.setColor(detail::sk_color(ink, ctx.opacity));
        // Skia counts from the right-hand side.
        ctx.canvas->drawArc(oval, *start_angle - 90, end - *start_angle, false,
                            paint);
    };
    draw_arc(*end_angle, palette.border);
    draw_arc(*angle, accent);
    const unit turn = *angle * std::numbers::pi_v<unit> / 180;
    const unit x = center.x + radius * std::sin(turn) - thumb / 2;
    const unit y = center.y - radius * std::cos(turn) - thumb / 2;
    detail::fill_rounded_rect(ctx, x, y, thumb, thumb, thumb / 2,
                              pressed && *enabled ? palette.accent_hovered
                                                  : accent);
    if (visual_focus && *enabled)
    {
        detail::stroke_rounded_rect(ctx, x, y, thumb, thumb, thumb / 2, 2,
                                    palette.focus);
    }
}

void dial::describe_accessibility(accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::slider;
    description.value = detail::accessible_number(*value);
    description.range = {std::min(*from, *to), std::max(*from, *to), *value};
    if (*enabled)
    {
        description.actions |=
            accessible_action::increase | accessible_action::decrease;
    }
}

bool dial::perform_accessibility_action(accessible_action action)
{
    if (!*enabled || (action != accessible_action::increase &&
                      action != accessible_action::decrease))
    {
        return control::perform_accessibility_action(action);
    }
    const unit step = *step_size != 0 ? *step_size : unit{0.1f};
    step_to(*value + (action == accessible_action::increase ? step : -step));
    return true;
}

} // namespace circle
