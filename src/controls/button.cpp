#include <circle/controls/button.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

button::button()
{
    redraw_on(flat, highlighted);
    update_implicit_size();
}

void button::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = std::max(
        unit{72},
        detail::measure_text_width(label_text(), palette.control_font_size) +
            palette.horizontal_padding * 2);
    implicit_height =
        palette.control_height + detail::extra_label_lines_height(
                                     label_text(), palette.control_font_size);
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
            fill = *pressed || *hovered ? palette.accent_hovered
                                        : palette.accent;
        else if (active && *pressed)
            fill = palette.surface_pressed;
        else if (active && *hovered)
            fill = palette.surface_hovered;
        detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                                  palette.corner_radius, fill);
    }
    if (!*flat || emphasized)
        detail::stroke_rounded_rect(
            ctx, 0, 0, *width, *height, palette.corner_radius,
            palette.border_width, emphasized ? palette.accent_hovered
                                              : palette.border);
    if (visual_focus && active)
    {
        detail::stroke_rounded_rect(ctx, 2, 2, *width - 4, *height - 4,
                                    std::max(0.0f, palette.corner_radius - 2),
                                    2, palette.focus);
    }
    const color ink =
        !active ? palette.foreground_disabled
        : emphasized ? palette.foreground_on_accent
                     : palette.foreground;
    detail::draw_centered_text(ctx, label_text(), ink,
                               palette.control_font_size, 0, 0, *width, *height,
                               detail::text_underline{mnemonic_range().first,
                                                      mnemonic_range().second});
}

} // namespace circle
