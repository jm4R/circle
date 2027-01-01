#include <circle/accessibility.hpp>
#include <circle/controls/tool_separator.hpp>

#include "private/control_paint.hpp"

namespace circle {

namespace {

// Basic ToolSeparator: a 1 x 30 line filling the area inside 6 px padding
// across it and 2 px along it.
constexpr unit line_thickness = 1;
constexpr unit line_length = 30;
constexpr unit padding_across = 6;
constexpr unit padding_along = 2;

} // namespace

tool_separator::tool_separator()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    orientation.value_changed().connect([this] {
        update_implicit_size();
        redraw();
    });
    update_implicit_size();
}

void tool_separator::update_implicit_size()
{
    const unit across = line_thickness + padding_across * 2;
    const unit along = line_length + padding_along * 2;
    implicit_width =
        orientation == circle::orientation::vertical ? across : along;
    implicit_height =
        orientation == circle::orientation::vertical ? along : across;
}

void tool_separator::draw(gfx::context ctx)
{
    const bool is_vertical = orientation == circle::orientation::vertical;
    const unit horizontal_padding =
        is_vertical ? padding_across : padding_along;
    const unit vertical_padding = is_vertical ? padding_along : padding_across;
    detail::fill_rounded_rect(ctx, horizontal_padding, vertical_padding,
                              *width - horizontal_padding * 2,
                              *height - vertical_padding * 2, 0,
                              resolved_theme().border);
}

void tool_separator::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::separator;
}

} // namespace circle
