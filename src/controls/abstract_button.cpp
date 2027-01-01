#include <circle/accessibility.hpp>
#include <circle/controls/abstract_button.hpp>
#include <circle/controls/button_group.hpp>

#include "private/apple_keys.hpp"
#include "private/control_paint.hpp"
#include "private/icon_image.hpp"
#include "private/mnemonic.hpp"

#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <algorithm>
#include <cmath>

namespace circle {

abstract_button::abstract_button()
    : icon_image_{std::make_unique<detail::icon_image>()}
{
    focus_policy = circle::focus_policy::strong_focus;
    text.value_changed() += [this](const std::string& value) {
        auto parsed = detail::parse_mnemonic(value);
        label_text_ = std::move(parsed.display);
        const bool marked =
            parsed.underline_start != parsed.none && !detail::apple_keyboard();
        mnemonic_start_ = marked ? parsed.underline_start : 0;
        mnemonic_end_ = marked ? parsed.underline_end : 0;
        mnemonic_key_ = parsed.key;
        update_implicit_size();
        update_baseline();
        redraw();
    };
    const auto relayout_icon_label = [this] {
        update_implicit_size();
        update_baseline();
        redraw();
    };
    icon.name.value_changed() += relayout_icon_label;
    icon.source.value_changed() += relayout_icon_label;
    icon.width.value_changed() += relayout_icon_label;
    icon.height.value_changed() += relayout_icon_label;
    icon.cache.value_changed() += relayout_icon_label;
    display.value_changed() += relayout_icon_label;
    height.value_changed() += [this] { update_baseline(); };
    icon.color.value_changed() += [this] {
        if (!applying_icon_color_)
        {
            icon_color_follows_style_ = false;
        }
        redraw();
    };
    const auto refresh_icon_color = [this] { update_icon_color(); };
    hovered.value_changed() += refresh_icon_color;
    pressed.value_changed() += refresh_icon_color;
    visual_focus.value_changed() += refresh_icon_color;
    checked.value_changed() += refresh_icon_color;
    checkable.value_changed() += [this] { redraw(); };
    checked.value_changed() += [this](bool value) {
        if (group_)
        {
            group_->update_checked(*this, value);
        }
        else if (value && auto_exclusive)
        {
            uncheck_auto_exclusive_siblings();
        }
        redraw();
    };
    enabled.value_changed() += [this](bool value) {
        if (!value)
        {
            cancel_pointer_state();
        }
        update_icon_color();
        redraw();
    };
    key_pressed.connect_own([this](key_event& ev) {
        if (!active_focus || !*enabled || ev.auto_repeat)
        {
            return;
        }
        if (accepts_click_key(ev.key))
        {
            held_ = false;
            pressed_ = true;
            if (auto_repeat)
            {
                start_hold_timer();
            }
            ev.accepted = true;
        }
    });
    key_released.connect_own([this](key_event& ev) {
        if (ev.auto_repeat || !pressed || !active_focus)
        {
            return;
        }
        if (accepts_click_key(ev.key))
        {
            stop_hold_timer();
            pressed_ = false;
            finish_click(!held_);
            ev.accepted = true;
        }
    });
}

abstract_button::~abstract_button() = default;

void abstract_button::on_theme_changed()
{
    control::on_theme_changed();
    update_icon_color();
    update_baseline();
}

unit abstract_button::label_baseline() const
{
    return icon_label_baseline(0, *height);
}

unit abstract_button::icon_label_baseline(unit y, unit height) const
{
    if (display == text_under_icon)
    {
        const auto parts = icon_label_layout();
        const unit above_text = parts.icon_extent.height + parts.spacing;
        y += (height - above_text - parts.text_extent.height) / 2 + above_text;
        height = parts.text_extent.height;
    }
    return detail::centered_text_baseline(label_text_, resolved_theme(), y,
                                          height);
}

void abstract_button::update_baseline()
{
    style_baseline_.apply(label_baseline());
}

color abstract_button::default_icon_color() const
{
    return color(0, 0, 0, 0);
}

void abstract_button::update_icon_color()
{
    if (!icon_color_follows_style_)
    {
        return;
    }
    applying_icon_color_ = true;
    icon.color = default_icon_color();
    applying_icon_color_ = false;
}

size abstract_button::icon_size() const
{
    auto* owner = const_cast<abstract_button*>(this)->scene();
    icon_image_->load(*icon.source, *icon.cache,
                      owner ? &owner->runtime_service() : runtime::current());
    return icon_image_->fitted_size(*icon.width, *icon.height);
}

abstract_button::icon_label_parts abstract_button::icon_label_layout() const
{
    const auto palette = resolved_theme();
    icon_label_parts parts;
    parts.show_text = display != icon_only && !label_text_.empty();
    parts.icon_extent = display != text_only ? icon_size() : size{};
    parts.show_icon =
        parts.icon_extent.width > 0 && parts.icon_extent.height > 0;
    if (parts.show_text)
    {
        parts.text_extent = {detail::measure_text_width(label_text_, palette),
                             detail::measure_text_height(label_text_, palette)};
    }
    parts.spacing =
        parts.show_icon && parts.show_text ? palette.item_spacing : 0;
    return parts;
}

size abstract_button::icon_label_implicit_size() const
{
    const auto [show_icon, show_text, icon_extent, text_extent, spacing] =
        icon_label_layout();
    if (display == text_under_icon)
    {
        return {std::max(icon_extent.width, text_extent.width),
                icon_extent.height + spacing + text_extent.height};
    }
    return {icon_extent.width + spacing + text_extent.width,
            std::max(icon_extent.height, text_extent.height)};
}

void abstract_button::draw_icon_label(gfx::context ctx, rect area, color ink,
                                      bool align_left) const
{
    const auto palette = resolved_theme();
    auto [show_icon, show_text, icon_extent, text_extent, spacing] =
        icon_label_layout();
    if (label_text_.find('\n') == std::string::npos)
    {
        const unit beside_text =
            display == text_under_icon ? 0 : icon_extent.width + spacing;
        text_extent.width =
            std::clamp(area.width - beside_text, unit{0}, text_extent.width);
    }
    const auto start_within = [&](unit extent) {
        return align_left ? area.x : area.x + (area.width - extent) / 2;
    };
    rect icon_bounds{0, 0, icon_extent.width, icon_extent.height};
    rect text_bounds{0, area.y, text_extent.width, area.height};
    if (display == text_under_icon)
    {
        const unit top = area.y + (area.height - (icon_extent.height + spacing +
                                                  text_extent.height)) /
                                      2;
        // Like IconLabel, the column is aligned and both parts are centred
        // within its width.
        const unit column_width =
            std::max(icon_extent.width, text_extent.width);
        const unit column_left = start_within(column_width);
        icon_bounds.x =
            std::round(column_left + (column_width - icon_extent.width) / 2);
        icon_bounds.y = std::round(top);
        text_bounds.x = column_left + (column_width - text_extent.width) / 2;
        text_bounds.y = top + icon_extent.height + spacing;
        text_bounds.height = text_extent.height;
    }
    else
    {
        const unit left =
            start_within(icon_extent.width + spacing + text_extent.width);
        icon_bounds.x = std::round(left);
        icon_bounds.y =
            std::round(area.y + (area.height - icon_extent.height) / 2);
        text_bounds.x = left + icon_extent.width + spacing;
    }
    if (show_icon)
    {
        icon_image_->draw(ctx, icon_bounds,
                          icon_color_follows_style_ ? ink : *icon.color);
    }
    if (show_text && align_left && display != text_under_icon)
    {
        // Like the label of a left-aligned IconLabel, every line starts at
        // the left edge.
        detail::draw_elided_text(
            ctx, label_text_, ink, palette, text_bounds.x, text_bounds.y,
            text_bounds.width, text_bounds.height, 0,
            detail::text_underline{mnemonic_start_, mnemonic_end_});
    }
    else if (show_text)
    {
        detail::draw_centered_text(
            ctx, label_text_, ink, palette, text_bounds.x, text_bounds.y,
            text_bounds.width, text_bounds.height,
            detail::text_underline{mnemonic_start_, mnemonic_end_});
    }
}

void abstract_button::start_hold_timer()
{
    stop_hold_timer();
    auto* owner = scene() ? &scene()->runtime_service() : runtime::current();
    if (!owner)
    {
        return;
    }
    hold_timer_ = make_ptr<timer>(*owner);
    if (auto_repeat)
    {
        // QQuickAbstractButton waits the delay, then repeats every interval:
        // each repeat is a release and a click while the button stays down.
        hold_timer_->interval =
            static_cast<unsigned>(std::max(1, *auto_repeat_delay));
        hold_timer_->triggered += [this, repeating = false]() mutable {
            if (!pressed || !*enabled)
            {
                return;
            }
            if (!repeating)
            {
                repeating = true;
                hold_timer_->interval =
                    static_cast<unsigned>(std::max(1, *auto_repeat_interval));
                hold_timer_->repeat = true;
                hold_timer_->restart();
                return;
            }
            auto self = item::tracking_from(this);
            released();
            if (self)
            {
                activate();
            }
        };
        hold_timer_->restart();
        return;
    }
    hold_timer_->interval = 800;
    hold_timer_->triggered += [this] {
        if (pressed && *enabled)
        {
            held_ = true;
            press_and_hold();
        }
    };
    hold_timer_->restart();
}

void abstract_button::stop_hold_timer()
{
    if (hold_timer_)
    {
        hold_timer_->stop();
        hold_timer_ = nullptr;
    }
}

void abstract_button::cancel_pointer_state()
{
    const bool was_pressed = *pressed;
    pointer_down_ = false;
    stop_hold_timer();
    control::cancel_pointer_state();
    if (was_pressed)
    {
        canceled();
    }
}

void abstract_button::on_event(event& ev)
{
    const bool was_pointer_down = pointer_down_;
    control::on_event(ev);
    const auto pointer_inside = [&] {
        return contains_point(ev.pointer.position.x, ev.pointer.position.y);
    };
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::press && pressed)
    {
        pointer_down_ = true;
        held_ = false;
        double_click_ = ev.pointer.click_count >= 2 &&
                        ev.pointer.button == mouse_button::left &&
                        double_clicked.connected();
        start_hold_timer();
        if (double_click_)
        {
            double_clicked();
        }
    }
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::cancel)
    {
        cancel_pointer_state();
    }
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::move)
    {
        // Like QQuickAbstractButton, a held button is pressed only while the
        // pointer is over it.
        if (pointer_down_)
        {
            const bool was_inside = *pressed;
            pressed_ = pointer_inside() || keeps_pressed_outside();
            if (*pressed && !was_inside && auto_repeat)
            {
                start_hold_timer();
            }
        }
        if (!pressed)
        {
            stop_hold_timer();
        }
    }
    if (ev.type == event_type::pointer &&
        ev.pointer.type == pointer_event_type::release &&
        ev.pointer.button == mouse_button::left && was_pointer_down)
    {
        pointer_down_ = false;
        stop_hold_timer();
        if (*enabled && (pointer_inside() || keeps_pressed_outside()))
        {
            finish_click(!held_ && !double_click_);
        }
        else
        {
            canceled();
        }
    }
}

void abstract_button::toggle()
{
    checked.set_current_value(!*checked);
}

bool abstract_button::next_check_state() const
{
    return !*checked;
}

void abstract_button::activate_mnemonic()
{
    auto self = item::tracking_from(this);
    force_active_focus(circle::focus_reason::shortcut);
    if (self)
    {
        activate();
    }
}

bool abstract_button::advance_check_state()
{
    const bool next = keeps_checked_on_click() || next_check_state();
    if (next == *checked)
    {
        return false;
    }
    checked.set_current_value(next);
    return true;
}

bool abstract_button::accepts_click_key(key_code key) const
{
    return key == key_code::space;
}

bool abstract_button::keeps_checked_on_click() const
{
    if (!checked)
    {
        return false;
    }
    if (group_)
    {
        return group_->exclusive;
    }
    return auto_exclusive;
}

void abstract_button::leave_button_group()
{
    if (auto group = group_)
    {
        group->remove_button(*this);
    }
}

void abstract_button::uncheck_auto_exclusive_siblings()
{
    if (!parent())
    {
        return;
    }
    for (auto& sibling : parent()->children())
    {
        auto* button =
            sibling ? dynamic_cast<abstract_button*>(sibling.get()) : nullptr;
        if (button && button != this && button->auto_exclusive &&
            !button->group_ && button->checkable && button->checked)
        {
            button->checked.set_current_value(false);
        }
    }
}

bool abstract_button::step_check_state()
{
    auto self = item::tracking_from(this);
    if (*enabled && checkable && advance_check_state() && self)
    {
        toggled();
    }
    return static_cast<bool>(self);
}

// Like Qt, the state changes before released() and clicked() report the click.
void abstract_button::finish_click(bool clicks)
{
    auto self = item::tracking_from(this);
    if (clicks && !step_check_state())
    {
        return;
    }
    released();
    if (self && clicks && *enabled)
    {
        clicked();
    }
}

void abstract_button::activate()
{
    if (*enabled && step_check_state())
    {
        clicked();
    }
}

void abstract_button::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::button;
    description.name = label_text_;
    description.actions |= accessible_action::press;
    if (pressed)
    {
        description.states |= accessible_state::pressed;
    }
    if (checkable)
    {
        description.states |= accessible_state::checkable;
        description.actions |= accessible_action::toggle;
        if (checked)
        {
            description.states |= accessible_state::checked;
        }
    }
}

bool abstract_button::perform_accessibility_action(accessible_action action)
{
    if (action == accessible_action::press ||
        (action == accessible_action::toggle && checkable))
    {
        activate();
        return true;
    }
    return control::perform_accessibility_action(action);
}

} // namespace circle
