#include <circle/controls/switch_control.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

switch_control::switch_control()
{
    checkable = true;
    update_implicit_size();
}

void switch_control::update_implicit_size()
{
    const auto palette = resolved_theme();
    const unit track_width = palette.indicator_size * 1.75f;
    implicit_width = track_width + palette.item_spacing +
                     detail::text_width_hint(*text, palette.control_font_size);
    implicit_height = std::max(palette.small_control_height,
                               palette.indicator_size);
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
    const float thumb_x = checked ? track_w - thumb - inset : inset;
    detail::fill_rounded_rect(ctx, thumb_x, y + inset, thumb, thumb,
                              thumb * 0.5f, palette.surface);
    if (focus && active)
        detail::stroke_rounded_rect(ctx, 0, y, track_w, track_h,
                                    track_h * 0.5f, 2, palette.focus);
    detail::draw_left_text(
        ctx, *text, active ? palette.foreground : palette.foreground_disabled,
        palette.control_font_size, track_w + palette.item_spacing, 0, *height);
}

} // namespace circle
