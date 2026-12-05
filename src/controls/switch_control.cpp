#include <circle/controls/switch_control.hpp>

#include <circle/behavior.hpp>
#include <circle/easing.hpp>
#include <circle/number_animation.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

switch_control::switch_control()
{
    checkable = true;
    auto animation = make_ptr<number_animation>();
    animation->easing = easing::in_out_cubic;
    indicator_behavior_ =
        &behavior_on(indicator_progress_, std::move(animation));
    update_motion();
    checked.value_changed() +=
        [this](bool value) { indicator_progress_ = value ? 1 : 0; };
    redraw_on(indicator_progress_);
    update_implicit_size();
}

void switch_control::update_motion()
{
    const auto palette = resolved_theme();
    indicator_behavior_->animation().duration =
        palette.medium_animation_duration;
    indicator_behavior_->enabled = scene() && palette.animations_enabled &&
                                   palette.medium_animation_duration > 0;
}

void switch_control::on_theme_changed()
{
    control::on_theme_changed();
    update_motion();
}

void switch_control::update_implicit_size()
{
    const auto palette = resolved_theme();
    const unit track_width = palette.indicator_size * 1.75f;
    implicit_width =
        track_width + palette.item_spacing +
        detail::measure_text_width(label_text(), palette.control_font_size);
    implicit_height = detail::label_control_height(
        label_text(), palette.control_font_size,
        std::max(palette.small_control_height, palette.indicator_size));
}

void switch_control::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const float track_h = std::min<float>(*height, palette.indicator_size);
    const float track_w = track_h * 1.75f;
    const float y = (*height - track_h) * 0.5f;
    const color track = checked ? palette.accent : palette.border;
    detail::fill_rounded_rect(ctx, 0, y, track_w, track_h, track_h * 0.5f,
                              active ? track : palette.foreground_disabled);
    const float inset = 2;
    const float thumb = track_h - inset * 2;
    const float travel = track_w - thumb - inset * 2;
    const float progress = std::clamp(*indicator_progress_, 0.0f, 1.0f);
    const float thumb_x = inset + travel * progress;
    detail::fill_rounded_rect(ctx, thumb_x, y + inset, thumb, thumb,
                              thumb * 0.5f, palette.surface);
    if (visual_focus && active)
    {
        detail::stroke_rounded_rect(ctx, 0, y, track_w, track_h, track_h * 0.5f,
                                    2, palette.focus);
    }
    detail::draw_label_text(ctx, label_text(),
                            active ? palette.foreground
                                   : palette.foreground_disabled,
                            palette.control_font_size,
                            track_w + palette.item_spacing, *width, 0, *height,
                            detail::text_underline{mnemonic_range().first,
                                                   mnemonic_range().second});
}

} // namespace circle
