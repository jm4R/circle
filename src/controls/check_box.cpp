#include <circle/accessibility.hpp>
#include <circle/controls/check_box.hpp>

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
        if (!synchronizing_)
        {
            synchronizing_ = true;
            check_state.set_current_value(value
                                              ? circle::check_state::checked
                                              : circle::check_state::unchecked);
            synchronizing_ = false;
        }
        indicator_progress_ = value ? 1 : 0;
    };
    check_state.value_changed() += [this](circle::check_state state) {
        if (!synchronizing_)
        {
            synchronizing_ = true;
            checked.set_current_value(state == circle::check_state::checked);
            synchronizing_ = false;
        }
        indicator_progress_ = state == circle::check_state::unchecked ? 0 : 1;
        redraw();
    };
    redraw_on(indicator_progress_);
    update_implicit_size();
}

bool check_box::advance_check_state()
{
    if (!tristate)
    {
        return abstract_button::advance_check_state();
    }
    switch (*check_state)
    {
    case circle::check_state::unchecked:
        check_state.set_current_value(circle::check_state::partially_checked);
        break;
    case circle::check_state::partially_checked:
        check_state.set_current_value(circle::check_state::checked);
        break;
    case circle::check_state::checked:
        check_state.set_current_value(circle::check_state::unchecked);
        break;
    }
    // QQuickCheckBox::nextCheckState sets a tri-state box's checkState
    // directly, so cycling it never emits toggled.
    return false;
}

void check_box::update_motion()
{
    const auto palette = resolved_theme();
    indicator_behavior_->animation().duration =
        palette.short_animation_duration;
    indicator_behavior_->enabled = scene() && palette.animations_enabled &&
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
    implicit_width =
        palette.indicator_size + palette.item_spacing +
        detail::measure_text_width(label_text(), palette.control_font_size);
    implicit_height = detail::label_control_height(
        label_text(), palette.control_font_size,
        std::max(palette.small_control_height, palette.indicator_size));
}

void check_box::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const float size = std::min<float>(*height, palette.indicator_size);
    const float y = (*height - size) * 0.5f;
    const bool partial = check_state == circle::check_state::partially_checked;
    const color marked = active ? palette.accent : palette.foreground_disabled;
    const color fill = checked || partial ? marked
                       : pressed          ? palette.surface_pressed
                       : hovered          ? palette.surface_hovered
                                          : palette.surface;
    detail::fill_rounded_rect(ctx, 0, y, size, size, 3, fill);
    detail::stroke_rounded_rect(
        ctx, 0, y, size, size, 3,
        visual_focus && active ? 2 : palette.border_width,
        visual_focus && active ? palette.focus : palette.border);

    const float progress = std::clamp(*indicator_progress_, 0.0f, 1.0f);
    if (progress > 0 && ctx.canvas)
    {
        SkPathBuilder builder;
        if (partial)
        {
            builder.moveTo(size * 0.26f, y + size * 0.5f);
            builder.lineTo(size * 0.74f, y + size * 0.5f);
        }
        else
        {
            builder.moveTo(size * 0.22f, y + size * 0.52f);
            builder.lineTo(size * 0.43f, y + size * 0.73f);
            builder.lineTo(size * 0.80f, y + size * 0.29f);
        }
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setStyle(SkPaint::kStroke_Style);
        paint.setStrokeCap(SkPaint::kRound_Cap);
        paint.setStrokeJoin(SkPaint::kRound_Join);
        paint.setStrokeWidth(2.2f);
        const auto ink = active ? color{0xffffff} : palette.surface;
        paint.setColor(SkColorSetARGB(gfx::apply_opacity(ink.a, ctx.opacity),
                                      ink.r, ink.g, ink.b));
        ctx.canvas->save();
        ctx.canvas->translate(size * 0.5f, y + size * 0.5f);
        ctx.canvas->scale(progress, progress);
        ctx.canvas->translate(-size * 0.5f, -(y + size * 0.5f));
        ctx.canvas->drawPath(builder.detach(), paint);
        ctx.canvas->restore();
    }

    detail::draw_label_text(ctx, label_text(),
                            active ? palette.foreground
                                   : palette.foreground_disabled,
                            palette.control_font_size,
                            size + palette.item_spacing, *width, 0, *height,
                            detail::text_underline{mnemonic_range().first,
                                                   mnemonic_range().second});
}

void check_box::describe_accessibility(
    accessible_description& description) const
{
    abstract_button::describe_accessibility(description);
    description.role = accessible_role::check_box;
    if (check_state == circle::check_state::partially_checked)
    {
        description.states |= accessible_state::mixed;
    }
}

} // namespace circle
