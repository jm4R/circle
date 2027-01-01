#include <circle/accessibility.hpp>
#include <circle/controls/tool_bar.hpp>

#include "private/control_paint.hpp"

namespace circle {

tool_bar::tool_bar()
{
    padding = 0;
    update_implicit_size();
}

unit tool_bar::background_height() const
{
    return resolved_theme().control_height;
}

void tool_bar::draw(gfx::context ctx)
{
    detail::fill_rounded_rect(ctx, 0, 0, *width, *height, 0,
                              resolved_theme().surface);
}

void tool_bar::describe_accessibility(accessible_description& description) const
{
    pane::describe_accessibility(description);
    description.role = accessible_role::tool_bar;
}

} // namespace circle
