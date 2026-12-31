#include <circle/accessibility.hpp>
#include <circle/controls/busy_indicator.hpp>

#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace circle {

namespace {
constexpr unit content_size = 48;
constexpr unit content_padding = 6;
constexpr int dot_count = 10;
} // namespace

busy_indicator::busy_indicator()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    running.value_changed() += [this] { update_animation(); };
    visible.value_changed() += [this] { update_animation(); };
    update_implicit_size();
}

busy_indicator::~busy_indicator() = default;

void busy_indicator::update_implicit_size()
{
    implicit_width = implicit_height = content_size + 2 * content_padding;
}

void busy_indicator::on_theme_changed()
{
    control::on_theme_changed();
    update_animation();
}

void busy_indicator::update_animation()
{
    const auto palette = resolved_theme();
    const bool animates = *running && *visible && scene() &&
                          palette.animations_enabled &&
                          palette.progress_animation_duration > 0;
    if (!animates)
    {
        if (animation_timer_)
        {
            animation_timer_->stop();
        }
        redraw();
        return;
    }
    if (!animation_timer_)
    {
        animation_timer_ = std::make_unique<timer>(scene()->runtime_service());
        animation_timer_->interval = 16;
        animation_timer_->repeat = true;
        animation_timer_->triggered += [this] {
            if (!scene())
            {
                animation_timer_->stop();
                return;
            }
            const unit turn = static_cast<unit>(
                std::max(1, resolved_theme().progress_animation_duration));
            phase_ = std::fmod(
                phase_ + static_cast<unit>(*animation_timer_->interval) / turn,
                1.0f);
            redraw();
        };
    }
    animation_timer_->start();
    redraw();
}

void busy_indicator::draw(gfx::context ctx)
{
    if (!*running)
    {
        return;
    }
    const auto palette = resolved_theme();
    const unit size =
        std::max(unit{0}, std::min(*width, *height) - 2 * content_padding);
    const unit dot = size / 8;
    const unit radius = (size - dot) / 2;
    for (int index = 0; index < dot_count; ++index)
    {
        const unit place = static_cast<unit>(index) / dot_count;
        const unit angle = 2 * std::numbers::pi_v<unit> * place;
        // The dot at the front is opaque and the ones behind it fade.
        const unit behind = std::fmod(phase_ - place + 1, 1.0f);
        const unit alpha = 1 - 0.8f * behind;
        auto ink = palette.foreground;
        ink.a = static_cast<std::uint8_t>(ink.a * alpha);
        detail::fill_rounded_rect(
            ctx, *width / 2 + radius * std::sin(angle) - dot / 2,
            *height / 2 - radius * std::cos(angle) - dot / 2, dot, dot, dot / 2,
            ink);
    }
}

void busy_indicator::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::progress_bar;
}

} // namespace circle
