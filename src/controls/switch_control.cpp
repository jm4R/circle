#include <circle/controls/switch_control.hpp>

#include <circle/behavior.hpp>
#include <circle/easing.hpp>
#include <circle/number_animation.hpp>

#include "private/control_paint.hpp"

#include <algorithm>
#include <cmath>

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
        [this](bool value) { position.set(value ? 1 : 0); };
    position.value_changed() +=
        [this](unit value) { indicator_progress_ = value; };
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

unit switch_control::track_width() const
{
    return std::min(*height, resolved_theme().indicator_size) * 1.75f;
}

bool switch_control::next_check_state() const
{
    return dragging_ ? *position > 0.5f : !*checked;
}

void switch_control::on_event(event& ev)
{
    const auto self = item::tracking_from(this);
    if (ev.type == event_type::pointer && *enabled)
    {
        const float x =
            map_to_local(ev.pointer.position.x, ev.pointer.position.y).first;
        if (ev.pointer.type == pointer_event_type::press &&
            ev.pointer.button == mouse_button::left)
        {
            press_x_ = x;
            pointer_down_ = true;
        }
        else if (ev.pointer.type == pointer_event_type::move && pointer_down_)
        {
            constexpr float drag_threshold = 10;
            dragging_ = dragging_ || std::abs(x - press_x_) >= drag_threshold;
            if (dragging_)
            {
                // The handle follows the pointer without a delay.
                indicator_behavior_->enabled = false;
                position.set(std::clamp(x / std::max(unit{1}, track_width()),
                                        unit{0}, unit{1}));
                if (!self)
                {
                    return;
                }
                update_motion();
            }
        }
    }
    abstract_button::on_event(ev);
    if (self && ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::release &&
        ev.pointer.button == mouse_button::left)
    {
        end_drag();
    }
}

void switch_control::cancel_pointer_state()
{
    const auto self = item::tracking_from(this);
    abstract_button::cancel_pointer_state();
    if (self)
    {
        end_drag();
    }
}

void switch_control::end_drag()
{
    dragging_ = pointer_down_ = false;
    position.set(*checked ? 1 : 0);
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
    implicit_width = track_width + palette.item_spacing +
                     detail::measure_text_width(label_text(), palette);
    implicit_height = detail::label_control_height(
        label_text(), palette,
        std::max(palette.small_control_height, palette.indicator_size));
}

void switch_control::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = *enabled;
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
    detail::draw_label_text(
        ctx, label_text(),
        active ? palette.foreground : palette.foreground_disabled, palette,
        track_w + palette.item_spacing, *width, 0, *height,
        detail::text_underline{mnemonic_range().first,
                               mnemonic_range().second});
}

} // namespace circle
