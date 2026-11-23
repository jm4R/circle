#include <circle/accessibility.hpp>
#include <circle/controls/tab_button.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

tab_button::tab_button()
{
    checkable = true;
    update_implicit_size();
}

void tab_button::update_implicit_size()
{
    const auto palette = resolved_theme();
    implicit_width = std::max(
        unit{64},
        detail::measure_text_width(label_text(), palette.control_font_size) +
            palette.horizontal_padding * 2);
    implicit_height =
        palette.control_height + detail::extra_label_lines_height(
                                     label_text(), palette.control_font_size);
}

void tab_button::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = effectively_enabled();
    if (pressed)
        detail::fill_rounded_rect(ctx, 1, 1, *width - 2, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_pressed);
    else if (hovered)
        detail::fill_rounded_rect(ctx, 1, 1, *width - 2, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_hovered);

    detail::draw_centered_text(
        ctx, label_text(),
        active ? palette.foreground : palette.foreground_disabled,
        palette.control_font_size, 0, 0, *width, *height - 2,
        detail::text_underline{mnemonic_range().first,
                               mnemonic_range().second});
    if (visual_focus && active)
    {
        detail::stroke_rounded_rect(
            ctx, 2, 2, *width - 4, *height - 6,
            std::max(unit{0}, palette.corner_radius - 2), 2, palette.focus);
    }
}

void tab_button::describe_accessibility(
    accessible_description& description) const
{
    abstract_button::describe_accessibility(description);
    description.role = accessible_role::page_tab;
    if (checked)
    {
        description.states |= accessible_state::selected;
    }
}

} // namespace circle
