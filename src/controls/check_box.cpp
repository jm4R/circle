#include <circle/controls/check_box.hpp>

#include <circle/application.hpp>
#include <circle/behavior.hpp>
#include <circle/easing.hpp>
#include <circle/number_animation.hpp>

#include "private/control_paint.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPathBuilder.h>

#include <algorithm>

namespace circle {

check_box::check_box()
{
    checkable = true;
    auto animation = make_ptr<number_animation>();
    animation->easing = easing::out_cubic;
    indicator_behavior_ =
        &behavior_on(indicator_progress_, std::move(animation));
    update_motion();
    checked.value_changed() += [this](bool value) {
        indicator_progress_ = value ? 1 : 0;
    };
    redraw_on(indicator_progress_);
    update_implicit_size();
}

void check_box::update_motion()
{
    const auto palette = resolved_theme();
    indicator_behavior_->animation().duration =
        palette.short_animation_duration;
    indicator_behavior_->enabled = scene() && app &&
                                   palette.animations_enabled &&
                                   palette.short_animation_duration > 0;
}

void check_box::on_theme_changed()
{
    control::on_theme_changed();
    update_motion();
}

void check_box::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = palette.indicator_size + palette.item_spacing +
                     detail::text_width_hint(*text, palette.control_font_size);
    implicit_height = std::max(palette.small_control_height,
                               palette.indicator_size);
}

void check_box::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const float size = std::min<float>(*height, palette.indicator_size);
    const float y = (*height - size) * 0.5f;
    const color fill = checked ? palette.accent
                       : pressed ? palette.surface_pressed
                       : hovered ? palette.surface_hovered
                                 : palette.surface;
    detail::fill_rounded_rect(ctx, 0, y, size, size, 3, fill);
    detail::stroke_rounded_rect(ctx, 0, y, size, size, 3,
                                focus && active ? 2 : palette.border_width,
                                focus && active ? palette.focus : palette.border);

    const float progress = std::clamp(*indicator_progress_, 0.0f, 1.0f);
    if (progress > 0 && ctx.canvas)
    {
        SkPathBuilder builder;
        builder.moveTo(size * 0.22f, y + size * 0.52f);
        builder.lineTo(size * 0.43f, y + size * 0.73f);
        builder.lineTo(size * 0.80f, y + size * 0.29f);
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        paint.setStrokeWidth(2.2f);
        const auto ink = active ? color{0xffffff} : palette.foreground_disabled;
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        ctx.canvas->save();
        ctx.canvas->translate(size * 0.5f, y + size * 0.5f);
        ctx.canvas->scale(progress, progress);
        ctx.canvas->translate(-size * 0.5f, -(y + size * 0.5f));
        ctx.canvas->drawPath(builder.detach(), paint);
        ctx.canvas->restore();
    }

    detail::draw_left_text(
        ctx, *text, active ? palette.foreground : palette.foreground_disabled,
        palette.control_font_size, size + palette.item_spacing, 0, *height);
}

} // namespace circle
