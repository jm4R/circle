#include <circle/button.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

button::button()
{
    update_implicit_size();
}

void button::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = std::max(
        unit{72}, detail::text_width_hint(*text, palette.control_font_size) +
                      palette.horizontal_padding * 2);
    implicit_height = palette.control_height;
}

void button::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const color fill = !active       ? palette.surface
                       : pressed     ? palette.surface_pressed
                       : hovered     ? palette.surface_hovered
                                     : palette.surface;
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                              palette.corner_radius, fill);
    detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                palette.corner_radius,
                                palette.border_width, palette.border);
    if (focus && active)
        detail::stroke_rounded_rect(ctx, 2, 2, *width - 4, *height - 4,
                                    std::max(0.0f, palette.corner_radius - 2),
                                    2, palette.focus);
    detail::draw_centered_text(
        ctx, *text, active ? palette.foreground : palette.foreground_disabled,
        palette.control_font_size, 0, 0, *width, *height);
}

} // namespace circle
