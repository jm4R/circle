#include <circle/controls/text_field.hpp>
#include <circle/scene.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {
namespace {

template <typename T>
void follow_theme(property<T>& target, T& applied, T next)
{
    if (*target == applied)
    {
        target = next;
    }
    applied = next;
}

} // namespace

text_field::text_field()
{
    vertical_alignment = align_vcenter;
    applied_theme_.color = *color;
    applied_theme_.selection_color = *selection_color;
    applied_theme_.selected_text_color = *selected_text_color;
    applied_theme_.placeholder_text_color = *placeholder_text_color;
    applied_theme_.pixel_size = *font.pixel_size;

    redraw_on(placeholder_text, placeholder_text_color, hovered_);
    enabled.value_changed() += [this] {
        if (!effectively_enabled())
        {
            cancel_pointer_state();
        }
        apply_theme();
    };
    focus.value_changed() += [this] { redraw(); };
    hover_enabled.value_changed() += [this](bool enabled_hover) {
        if (!enabled_hover)
        {
            hovered_ = false;
        }
    };

    apply_theme();
}

bool text_field::is_mouse_target() const
{
    return effectively_enabled();
}

bool text_field::effectively_enabled() const
{
    for (const item* current = this; current; current = current->parent.get())
    {
        if (!current->enabled)
        {
            return false;
        }
    }
    return true;
}

circle::theme text_field::resolved_theme() const
{
    if (const auto* owner = scene())
    {
        return *owner->theme;
    }
    return light_theme();
}

void text_field::update_implicit_size()
{
    implicit_width =
        std::max<unit>(implicit_background_width(),
                       *content_width + *left_padding + *right_padding);
    implicit_height =
        std::max<unit>(resolved_theme().control_height,
                       *content_height + *top_padding + *bottom_padding);
}

void text_field::apply_theme()
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    follow_theme(color, applied_theme_.color,
                 active ? palette.foreground : palette.foreground_disabled);
    follow_theme(selection_color, applied_theme_.selection_color,
                 palette.selection);
    follow_theme(selected_text_color, applied_theme_.selected_text_color,
                 palette.foreground);
    follow_theme(placeholder_text_color, applied_theme_.placeholder_text_color,
                 active ? palette.foreground_muted
                        : palette.foreground_disabled);
    follow_theme(font.pixel_size, applied_theme_.pixel_size,
                 palette.control_font_size);
    follow_theme(left_padding, applied_theme_.left_padding,
                 palette.horizontal_padding);
    follow_theme(right_padding, applied_theme_.right_padding,
                 palette.horizontal_padding);
    update_implicit_size();
    redraw();
}

void text_field::on_theme_changed()
{
    apply_theme();
}

void text_field::cancel_pointer_state()
{
    hovered_ = false;
    pressed_ = false;
    redraw();
}

void text_field::on_event(event& ev)
{
    if (ev.type == event_type::pointer)
    {
        if (!effectively_enabled())
        {
            cancel_pointer_state();
            return;
        }
        const auto& pointer = ev.pointer;
        const bool inside =
            contains_point(pointer.position.x, pointer.position.y);
        switch (pointer.type)
        {
        case pointer_event_type::move:
            hovered_ = hover_enabled && inside;
            break;
        case pointer_event_type::press:
            if (pointer.button == mouse_button::left && inside)
            {
                hovered_ = *hover_enabled;
                pressed_ = true;
                redraw();
            }
            break;
        case pointer_event_type::release:
            if (pointer.button == mouse_button::left)
            {
                hovered_ = hover_enabled && inside;
                pressed_ = false;
                redraw();
            }
            break;
        case pointer_event_type::cancel:
            cancel_pointer_state();
            break;
        }
    }
    text_input::on_event(ev);
}

void text_field::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const bool editing = focus && active;
    const circle::color fill = pressed_   ? palette.surface_pressed
                               : hovered_ ? palette.surface_hovered
                                          : palette.surface;
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, palette.corner_radius,
                              fill);
    detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                palette.corner_radius,
                                editing ? 2 : palette.border_width,
                                editing ? palette.focus : palette.border);

    if (text->empty() && preedit_text->empty() && !placeholder_text->empty())
    {
        detail::draw_left_text(ctx, *placeholder_text, *placeholder_text_color,
                               *font.pixel_size, *left_padding, 0, *height);
    }
    text_input::draw(ctx);
}

} // namespace circle
