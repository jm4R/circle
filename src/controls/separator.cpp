#include <circle/accessibility.hpp>
#include <circle/controls/separator.hpp>

#include "private/control_paint.hpp"

#include <algorithm>

namespace circle {

separator::separator()
{
    cursor_shape = circle::cursor_shape::arrow_cursor;
    orientation.value_changed().connect([this] { update_implicit_size(); });
    thickness.value_changed().connect([this] {
        update_implicit_size();
        redraw();
    });
    update_implicit_size();
}

void separator::update_implicit_size()
{
    const unit line = std::max(unit{0}, *thickness);
    if (orientation == circle::orientation::horizontal)
    {
        implicit_width = 1;
        implicit_height = line;
    }
    else
    {
        implicit_width = line;
        implicit_height = 1;
    }
}

void separator::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    if (orientation == circle::orientation::horizontal)
    {
        const float line =
            std::min<float>(*height, std::max(unit{0}, *thickness));
        detail::fill_rounded_rect(ctx, 0, (*height - line) / 2, *width, line,
                                  line / 2, palette.border);
    }
    else
    {
        const float line =
            std::min<float>(*width, std::max(unit{0}, *thickness));
        detail::fill_rounded_rect(ctx, (*width - line) / 2, 0, line, *height,
                                  line / 2, palette.border);
    }
}

void separator::describe_accessibility(
    accessible_description& description) const
{
    control::describe_accessibility(description);
    description.role = accessible_role::separator;
}

} // namespace circle
