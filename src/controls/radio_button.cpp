#include <circle/controls/radio_button.hpp>

#include <circle/application.hpp>
#include <circle/behavior.hpp>
#include <circle/easing.hpp>
#include <circle/number_animation.hpp>

#include "private/control_paint.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>

#include <algorithm>

namespace circle {

radio_button::radio_button()
{
    checkable = true;
    auto animation = make_ptr<number_animation>();
    animation->easing = easing::out_cubic;
    indicator_behavior_ =
        &behavior_on(indicator_progress_, std::move(animation));
    update_motion();
    checked.value_changed() += [this](bool value) {
        indicator_progress_ = value ? 1 : 0;
        if (value)
            enforce_exclusive();
    };
    redraw_on(indicator_progress_);
    update_implicit_size();
}

void radio_button::update_motion()
{
    const auto palette = resolved_theme();
    indicator_behavior_->animation().duration =
        palette.short_animation_duration;
    indicator_behavior_->enabled = scene() && app &&
                                   palette.animations_enabled &&
                                   palette.short_animation_duration > 0;
}

void radio_button::on_theme_changed()
{
    control::on_theme_changed();
    update_motion();
}

bool radio_button::next_check_state() const
{
    return true;
}

void radio_button::enforce_exclusive()
{
    if (updating_group_ || !parent)
        return;
    updating_group_ = true;
    for (auto& sibling : parent->children())
    {
        auto* radio = sibling ? dynamic_cast<radio_button*>(sibling.get()) : nullptr;
        if (radio && radio != this && *radio->group == *group && radio->checked)
            radio->checked = false;
    }
    updating_group_ = false;
}

void radio_button::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = palette.indicator_size + palette.item_spacing +
                     detail::text_width_hint(*text, palette.control_font_size);
    implicit_height = std::max(palette.small_control_height,
                               palette.indicator_size);
}

void radio_button::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const float size = std::min<float>(*height, palette.indicator_size);
    const float y = (*height - size) * 0.5f;
    const color fill = pressed ? palette.surface_pressed
                       : hovered ? palette.surface_hovered
                                 : palette.surface;
    detail::fill_rounded_rect(ctx, 0, y, size, size, size * 0.5f, fill);
    detail::stroke_rounded_rect(ctx, 0, y, size, size, size * 0.5f,
                                focus && active ? 2 : palette.border_width,
                                focus && active ? palette.focus : palette.border);
    const float progress = std::clamp(*indicator_progress_, 0.0f, 1.0f);
    if (progress > 0)
    {
        const float dot = size * 0.48f * progress;
        detail::fill_rounded_rect(ctx, (size - dot) * 0.5f,
                                  y + (size - dot) * 0.5f, dot, dot,
                                  dot * 0.5f,
                                  active ? palette.accent
                                         : palette.foreground_disabled);
    }
    detail::draw_left_text(
        ctx, *text, active ? palette.foreground : palette.foreground_disabled,
        palette.control_font_size, size + palette.item_spacing, 0, *height);
}

} // namespace circle
