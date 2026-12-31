#include <circle/flickable.hpp>

#include <circle/easing.hpp>
#include <circle/number_animation.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkRect.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace circle {

flickable::flickable()
{

    // A size change moves only its own axis back into bounds, and an internal
    // move keeps a binding on content_x/content_y.
    auto clamp_x = [this] {
        content_x.set_current_value(std::clamp(
            *content_x, unit{0}, std::max(unit{0}, *content_width - *width)));
    };
    auto clamp_y = [this] {
        content_y.set_current_value(std::clamp(
            *content_y, unit{0}, std::max(unit{0}, *content_height - *height)));
    };
    content_width.value_changed().connect(clamp_x);
    width.value_changed().connect(clamp_x);
    content_height.value_changed().connect(clamp_y);
    height.value_changed().connect(clamp_y);

    interactive.value_changed().connect([this](bool is_interactive) {
        if (!is_interactive)
        {
            cancel_pointer_state();
        }
    });
    redraw_on(content_x, content_y, content_width, content_height);
}

flickable::~flickable() = default;

namespace {

std::uint64_t pointer_time(std::uint64_t timestamp)
{
    if (timestamp != 0)
    {
        return timestamp;
    }
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

} // namespace

void flickable::set_moving(bool value)
{
    if (*moving == value)
    {
        return;
    }
    auto self = tracking_from(this);
    moving.set(value);
    if (!self || *moving != value)
    {
        return;
    }
    if (value)
    {
        movement_started();
    }
    else
    {
        movement_ended();
    }
}

void flickable::flick(unit x_velocity, unit y_velocity)
{
    cancel_flick();
    auto* owner = scene() ? &scene()->runtime_service() : runtime::current();
    const unit limit = *maximum_flick_velocity;
    const unit deceleration = std::max(unit{1}, *flick_deceleration);
    x_velocity = can_scroll_horizontally()
                     ? std::clamp(x_velocity, -limit, limit)
                     : unit{0};
    y_velocity = can_scroll_vertically() ? std::clamp(y_velocity, -limit, limit)
                                         : unit{0};
    if (!owner || (x_velocity == 0 && y_velocity == 0))
    {
        return;
    }
    flick_shift_ = {};
    // Constant deceleration from v over T = v / a covers v * T / 2 and follows
    // an out-quad curve; a bound shortens the distance and stops the flick
    // there.
    const auto start_axis = [&](ptr<number_animation>& animation,
                                property<unit>& position, unit velocity,
                                const property<unit>& extent,
                                const property<unit>& viewport,
                                const float& shift) {
        if (velocity == 0)
        {
            return;
        }
        const unit speed = std::abs(velocity);
        const unit distance = speed * speed / (2 * deceleration);
        const unit target =
            std::clamp(*position + (velocity > 0 ? distance : -distance),
                       unit{0}, std::max(unit{0}, *extent - *viewport));
        const unit travelled = std::abs(target - *position);
        if (travelled < 0.5f)
        {
            return;
        }
        const unit seconds = std::sqrt(2 * travelled / deceleration);
        animation = make_ptr<number_animation>(*owner);
        animation->from = *position;
        animation->to = target;
        animation->duration =
            std::max(1, static_cast<int>(std::lround(seconds * 1000)));
        animation->easing = easing::out_quad;
        // A content or viewport resize can invalidate the end during playback.
        animation->set_output([self = tracking_from(this),
                               playback = tracking_from(animation.get()),
                               &position, &extent, &viewport, &shift,
                               original_target = target](unit sample) mutable {
            sample += shift;
            const unit target = original_target + shift;
            const unit end = std::max(unit{0}, *extent - *viewport);
            position.set_current_value(std::clamp(sample, unit{0}, end));
            if (self && playback && *playback->running &&
                (end == 0 || (sample >= end && target > end)))
            {
                playback->stop();
                self->finish_flick_axis();
            }
        });
        animation->finished += [this] { finish_flick_axis(); };
        ++flick_axes_;
    };
    // Content moves opposite to the finger, so its velocity is negated.
    start_axis(flick_x_, content_x, -x_velocity, content_width, width,
               flick_shift_.x);
    start_axis(flick_y_, content_y, -y_velocity, content_height, height,
               flick_shift_.y);
    if (flick_axes_ == 0)
    {
        return;
    }
    horizontal_velocity.set(x_velocity);
    vertical_velocity.set(y_velocity);
    flicking.set(true);
    set_moving(true);
    flick_started();
    if (flick_x_)
    {
        flick_x_->start();
    }
    if (flick_y_)
    {
        flick_y_->start();
    }
}

void flickable::move_by_wheel()
{
    auto* owner = scene();
    if (!owner)
    {
        return;
    }
    if (!wheel_timer_)
    {
        // The wheel has no end event; Qt reports a movement for about as long
        // after a single step.
        constexpr unsigned movement_time = 250;
        wheel_timer_ = std::make_unique<timer>(owner->runtime_service());
        wheel_timer_->interval = movement_time;
        wheel_timer_->triggered +=
            [this] { set_moving(*dragging || *flicking); };
    }
    wheel_timer_->restart();
    set_moving(true);
}

void flickable::shift_content_position(unit dx, unit dy)
{
    flick_shift_.x += dx;
    flick_shift_.y += dy;
    content_x.set_current_value(*content_x + dx);
    content_y.set_current_value(*content_y + dy);
}

void flickable::finish_flick_axis()
{
    if (flick_axes_ > 0 && --flick_axes_ == 0)
    {
        flicking.set(false);
        horizontal_velocity.set(0);
        vertical_velocity.set(0);
        flick_ended();
        set_moving(*dragging);
    }
}

void flickable::cancel_flick()
{
    const bool was_flicking = *flicking;
    flick_axes_ = 0;
    if (flick_x_)
    {
        flick_x_->stop();
        flick_x_ = {};
    }
    if (flick_y_)
    {
        flick_y_->stop();
        flick_y_ = {};
    }
    if (was_flicking)
    {
        flicking.set(false);
        horizontal_velocity.set(0);
        vertical_velocity.set(0);
        flick_ended();
        set_moving(*dragging);
    }
}

void flickable::render_content(gfx::context item_ctx)
{
    ensure_polished();

    item_ctx.canvas->save();
    if (clip)
    {
        item_ctx.canvas->clipRect(SkRect::MakeWH(*width, *height));
    }
    const auto draw_content = [&](bool negative_z) {
        item_ctx.canvas->save();
        item_ctx.canvas->translate(-static_cast<float>(*content_x),
                                   -static_cast<float>(*content_y));
        render_children(item_ctx, negative_z);
        item_ctx.canvas->restore();
    };
    if (has_negative_z_children())
    {
        draw_content(true);
    }
    draw(item_ctx);
    draw_content(false);
    item_ctx.canvas->restore();
}

bool flickable::is_mouse_target() const
{
    return true;
}

void flickable::cancel_pointer_state()
{
    if (!dragging)
    {
        return;
    }
    auto self = tracking_from(this);
    dragging.set(false);
    if (!self || dragging || flicking)
    {
        return;
    }
    horizontal_velocity.set(0);
    if (!self || dragging || flicking)
    {
        return;
    }
    vertical_velocity.set(0);
    if (self && !dragging && !flicking)
    {
        set_moving(false);
    }
}

void flickable::on_event(event& ev)
{
    if (ev.type == event_type::pointer)
    {
        const auto local =
            map_to_local(ev.pointer.position.x, ev.pointer.position.y);
        switch (ev.pointer.type)
        {
        case pointer_event_type::press:
            if (ev.pointer.button == mouse_button::left && interactive)
            {
                cancel_flick();
                dragging.set(true);
                set_moving(true);
                drag_last_x_ = local.first;
                drag_last_y_ = local.second;
                velocity_.reset({local.first, local.second},
                                pointer_time(ev.pointer.timestamp));
                ev.pointer.accepted = true;
            }
            break;

        case pointer_event_type::cancel:
            cancel_pointer_state();
            break;

        case pointer_event_type::release:
            if (*dragging && ev.pointer.button == mouse_button::left)
            {
                dragging.set(false);
                horizontal_velocity.set(0);
                vertical_velocity.set(0);
                const auto velocity = velocity_.velocity();
                constexpr unit minimum_flick_velocity = 50;
                if (std::hypot(velocity.x, velocity.y) >=
                    minimum_flick_velocity)
                {
                    flick(velocity.x, velocity.y);
                }
                if (!*flicking)
                {
                    set_moving(false);
                }
            }
            break;

        case pointer_event_type::move:
            if (*dragging)
            {
                const float dx = local.first - drag_last_x_;
                const float dy = local.second - drag_last_y_;

                content_x.set_current_value(*content_x - static_cast<unit>(dx));
                content_y.set_current_value(*content_y - static_cast<unit>(dy));
                clamp_content_position();

                drag_last_x_ = local.first;
                drag_last_y_ = local.second;
                velocity_.add({local.first, local.second},
                              pointer_time(ev.pointer.timestamp));
                const auto velocity = velocity_.velocity();
                horizontal_velocity.set(velocity.x);
                vertical_velocity.set(velocity.y);
            }
            break;
        }
        return;
    }

    if (ev.type != event_type::wheel || !owner_wheel_enabled_ || !*interactive)
    {
        return;
    }

    constexpr float scroll_speed = 40.0f;
    float scene_dx = ev.wheel.pixel_delta.x;
    float scene_dy = ev.wheel.pixel_delta.y;
    if (scene_dx == 0.0f && scene_dy == 0.0f)
    {
        scene_dx = ev.wheel.angle_delta.x * scroll_speed;
        scene_dy = ev.wheel.angle_delta.y * scroll_speed;
    }

    const auto local_origin =
        map_to_local(ev.wheel.position.x, ev.wheel.position.y);
    const auto local_delta_end = map_to_local(ev.wheel.position.x + scene_dx,
                                              ev.wheel.position.y + scene_dy);
    float dx = local_delta_end.first - local_origin.first;
    float dy = local_delta_end.second - local_origin.second;

    // A plain wheel only reports the vertical axis, so drive the horizontal
    // one with it when that is the only axis that can scroll.
    if (dx == 0.0f && can_scroll_horizontally() && !can_scroll_vertically())
    {
        dx = dy;
        dy = 0.0f;
    }

    cancel_flick();
    const auto old_x = *content_x;
    const auto old_y = *content_y;
    content_x.set_current_value(old_x - dx);
    content_y.set_current_value(old_y - dy);
    clamp_content_position();
    ev.wheel.accepted = *content_x != old_x || *content_y != old_y;
    if (ev.wheel.accepted)
    {
        move_by_wheel();
    }
}

void flickable::draw(gfx::context ctx)
{
    // flickable itself is transparent — children are offset
}

std::pair<float, float> flickable::to_children_space(float local_x,
                                                     float local_y) const
{
    return {local_x + static_cast<float>(*content_x),
            local_y + static_cast<float>(*content_y)};
}

std::pair<float, float> flickable::from_children_space(float child_x,
                                                       float child_y) const
{
    return {child_x - static_cast<float>(*content_x),
            child_y - static_cast<float>(*content_y)};
}

bool flickable::can_scroll_horizontally() const
{
    return *content_width > *width;
}

bool flickable::can_scroll_vertically() const
{
    return *content_height > *height;
}

void flickable::clamp_content_position()
{
    const unit max_x = std::max(unit(0), *content_width - *width);
    const unit max_y = std::max(unit(0), *content_height - *height);
    content_x.set_current_value(std::clamp(*content_x, unit(0), max_x));
    content_y.set_current_value(std::clamp(*content_y, unit(0), max_y));
}

} // namespace circle
