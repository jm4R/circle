#include "private/accessible_value.hpp"
#include <circle/accessibility.hpp>
#include <circle/controls/progress_bar.hpp>

#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
#include <cmath>

namespace circle {

progress_bar::progress_bar()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    auto range_changed = [this] {
        clamp_value();
        update_position();
    };
    from.value_changed() += range_changed;
    to.value_changed() += range_changed;
    value.value_changed() += range_changed;
    indeterminate.value_changed() +=
        [this] { update_indeterminate_animation(); };
    visible.value_changed() += [this] { update_indeterminate_animation(); };
    update_position();
    update_implicit_size();
}

void progress_bar::clamp_value()
{
    if (clamping_)
    {
        return;
    }
    const auto low = std::min(*from, *to);
    const auto high = std::max(*from, *to);
    const auto limited = std::clamp(*value, low, high);
    if (limited != *value)
    {
        clamping_ = true;
        value.set_current_value(limited);
        clamping_ = false;
    }
}

progress_bar::~progress_bar() = default;

void progress_bar::update_position()
{
    const unit span = *to - *from;
    const unit normalized =
        span == 0 ? 0 : std::clamp((*value - *from) / span, unit{0}, unit{1});
    position.set(normalized);
    visual_position.set(normalized);
    redraw();
}

void progress_bar::update_indeterminate_animation()
{
    const auto palette = resolved_theme();
    const bool animate =
        palette.animations_enabled && palette.progress_animation_duration > 0;
    if (!*indeterminate || !*visible || !animate)
    {
        if (animation_timer_)
        {
            animation_timer_->stop();
        }
        // Keep a static centered segment in reduced-motion mode so the
        // indeterminate state remains visually distinct without movement.
        animation_phase_ = *indeterminate ? 0.5f : 0;
        redraw();
        return;
    }

    if (!scene())
    {
        redraw();
        return;
    }

    if (!animation_timer_)
    {
        animation_timer_ = std::make_unique<timer>(scene()->runtime_service());
        animation_timer_->interval = 16;
        animation_timer_->repeat = true;
        animation_timer_->triggered.connect([this] {
            const auto palette = resolved_theme();
            if (!*indeterminate || !*visible || !scene() ||
                !palette.animations_enabled ||
                palette.progress_animation_duration <= 0)
            {
                animation_timer_->stop();
                return;
            }
            animation_phase_ =
                std::fmod(animation_phase_ +
                              static_cast<unit>(*animation_timer_->interval) /
                                  palette.progress_animation_duration,
                          1.0f);
            redraw();
        });
    }
    if (!*animation_timer_->running)
    {
        animation_timer_->restart();
    }
}

void progress_bar::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = 160;
    implicit_height = palette.slider_track_thickness;
}

void progress_bar::on_theme_changed()
{
    control::on_theme_changed();
    update_indeterminate_animation();
}

void progress_bar::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const float h = std::min<float>(*height, palette.slider_track_thickness);
    const float y = (*height - h) * 0.5f;
    detail::fill_rounded_rect(ctx, 0, y, *width, h, h * 0.5f, palette.border);
    if (!*indeterminate)
    {
        detail::fill_rounded_rect(ctx, 0, y, *width * *visual_position, h,
                                  h * 0.5f, palette.accent);
        return;
    }

    const unit segment = std::max(h, *width * 0.35f);
    const unit left = animation_phase_ * (*width + segment) - segment;
    const unit clipped_left = std::max(unit{0}, left);
    const unit clipped_right = std::min(*width, left + segment);
    if (clipped_right > clipped_left)
    {
        detail::fill_rounded_rect(ctx, clipped_left, y,
                                  clipped_right - clipped_left, h, h * 0.5f,
                                  palette.accent);
    }
}

void progress_bar::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::progress_bar;
    if (!indeterminate)
    {
        description.value = detail::accessible_number(*value);
        description.range = {std::min(*from, *to), std::max(*from, *to),
                             *value};
    }
}

} // namespace circle
