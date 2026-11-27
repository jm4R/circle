#include <circle/controls/tool_button.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

namespace {

// Basic ToolButton.padding.
constexpr unit content_padding = 6;

} // namespace

tool_button::tool_button()
{
    update_icon_color();
    update_implicit_size();
}

void tool_button::update_implicit_size()
{
    const auto palette = resolved_theme();
    const auto content = icon_label_implicit_size();
    const unit text_lines_height =
        *display == icon_only ? unit{0}
                              : detail::extra_label_lines_height(
                                    label_text(), palette.control_font_size);
    // The Basic background is a square of the control height.
    implicit_width =
        std::max(palette.control_height, content.width + content_padding * 2);
    implicit_height = std::max(palette.control_height + text_lines_height,
                               content.height + content_padding * 2);
}

color tool_button::default_icon_color() const
{
    const auto palette = resolved_theme();
    if (!effectively_enabled())
    {
        return palette.foreground_disabled;
    }
    return *visual_focus ? palette.focus : palette.foreground;
}

void tool_button::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    const bool down_look = *pressed || *checked || *highlighted;
    if (active && (down_look || *hovered || *visual_focus))
    {
        const color fill = *pressed || (down_look && !*hovered)
                               ? palette.surface_pressed
                           : *hovered ? palette.surface_hovered
                                      : palette.surface;
        detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                                  palette.corner_radius, fill);
    }
    else if (!active && (*checked || *highlighted))
    {
        detail::fill_rounded_rect(ctx, 0, 0, *width, *height,
                                  palette.corner_radius, palette.surface);
    }
    if (visual_focus && active)
    {
        detail::stroke_rounded_rect(ctx, 1, 1, *width - 2, *height - 2,
                                    std::max(0.0f, palette.corner_radius - 1),
                                    2, palette.focus);
    }
    draw_icon_label(ctx,
                    {content_padding, 0, *width - content_padding * 2, *height},
                    default_icon_color());
}

} // namespace circle
