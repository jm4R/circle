#include <circle/accessibility.hpp>
#include <circle/controls/menu_separator.hpp>

#include "private/control_paint.hpp"

namespace circle {

namespace {

// Basic MenuSeparator: a 1 px line inside 2 px padding along it and 6 px
// across it.
constexpr unit line_thickness = 1;
constexpr unit padding_across = 6;
constexpr unit padding_along = 2;

} // namespace

menu_separator::menu_separator()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    update_implicit_size();
}

void menu_separator::update_implicit_size()
{
    implicit_width = resolved_theme().menu_width;
    implicit_height = line_thickness + padding_across * 2;
}

void menu_separator::draw(gfx::context ctx)
{
    detail::fill_rounded_rect(
        ctx, padding_along, padding_across, *width - padding_along * 2,
        *height - padding_across * 2, 0, resolved_theme().border);
}

void menu_separator::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::separator;
}

} // namespace circle
