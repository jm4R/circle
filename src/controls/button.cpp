#include <circle/controls/button.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

namespace {

// Basic Button.padding, which the icon content keeps from the edges.
constexpr unit content_vertical_padding = 6;

} // namespace

button::button()
{
    icon.width = 24;
    icon.height = 24;
    redraw_on(flat, highlighted);
    flat.value_changed() += [this] { update_icon_color(); };
    highlighted.value_changed() += [this] { update_icon_color(); };
    update_icon_color();
    update_implicit_size();
}

void button::update_implicit_size()
{
    const auto palette = resolved_theme();
    const auto content = icon_label_implicit_size();
    const unit text_lines_height =
        *display == icon_only ? unit{0}
                              : detail::extra_label_lines_height(
                                    label_text(), palette.control_font_size);
    implicit_width =
        std::max(unit{72}, content.width + palette.horizontal_padding * 2);
    implicit_height = std::max(palette.control_height + text_lines_height,
                               content.height + content_vertical_padding * 2);
}

color button::default_icon_color() const
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    // As in the Basic style, a checked button looks highlighted.
    const bool emphasized = active && (*highlighted || *checked);
    return !active      ? palette.foreground_disabled
           : emphasized ? palette.foreground_on_accent
                        : palette.foreground;
}

void button::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    // As in the Basic style, a checked button looks highlighted.
    const bool emphasized = active && (*highlighted || *checked);
    const bool show_surface = !*flat || emphasized || *pressed || *hovered;
    if (show_surface)
    {
        color fill = palette.surface;
        if (active && emphasized)
        {
            fill =
                *pressed || *hovered ? palette.accent_hovered : palette.accent;
        }
        else if (active && *pressed)
        {
            fill = palette.surface_pressed;
        }
        else if (active && *hovered)
        {
            fill = palette.surface_hovered;
        }
        detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                                  palette.corner_radius, fill);
    }
    if (!*flat || emphasized)
    {
        detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                    palette.corner_radius, palette.border_width,
                                    emphasized ? palette.accent_hovered
                                               : palette.border);
    }
    if (visual_focus && active)
    {
        detail::stroke_rounded_rect(ctx, 2, 2, *width - 4, *height - 4,
                                    std::max(0.0f, palette.corner_radius - 2),
                                    2, palette.focus);
    }
    draw_icon_label(ctx,
                    {palette.horizontal_padding, 0,
                     *width - palette.horizontal_padding * 2, *height},
                    default_icon_color());
}

} // namespace circle
