#include <circle/accessibility.hpp>
#include <circle/controls/tab_button.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {
namespace {

// Basic TabButton.padding, which the icon content keeps from the edges.
constexpr unit content_vertical_padding = 6;

} // namespace

tab_button::tab_button()
{
    checkable = true;
    auto_exclusive = true;
    icon.width = 24;
    icon.height = 24;
    update_icon_color();
    update_implicit_size();
}

void tab_button::update_implicit_size()
{
    const auto palette = resolved_theme();
    const auto content = icon_label_implicit_size();
    const unit text_lines_height =
        *display == icon_only ? unit{0}
                              : detail::extra_label_lines_height(
                                    label_text(), palette.control_font_size);
    implicit_width =
        std::max(unit{64}, content.width + palette.horizontal_padding * 2);
    implicit_height = std::max(palette.control_height + text_lines_height,
                               content.height + content_vertical_padding * 2);
}

unit tab_button::label_baseline() const
{
    return icon_label_baseline(0, *height - 2);
}

color tab_button::default_icon_color() const
{
    const auto palette = resolved_theme();
    return *enabled ? palette.foreground : palette.foreground_disabled;
}

void tab_button::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    const bool active = *enabled;
    if (pressed)
    {
        detail::fill_rounded_rect(ctx, 1, 1, *width - 2, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_pressed);
    }
    else if (hovered)
    {
        detail::fill_rounded_rect(ctx, 1, 1, *width - 2, *height - 2,
                                  palette.corner_radius,
                                  palette.surface_hovered);
    }

    draw_icon_label(ctx,
                    {palette.horizontal_padding, 0,
                     *width - palette.horizontal_padding * 2, *height - 2},
                    default_icon_color());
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
