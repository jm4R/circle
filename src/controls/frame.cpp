#include <circle/accessibility.hpp>
#include <circle/controls/frame.hpp>

#include "private/control_paint.hpp"

namespace circle {

void frame::draw(gfx::context ctx)
{
    const auto palette = resolved_theme();
    detail::stroke_rounded_rect(ctx, 0, 0, *width, *height,
                                palette.corner_radius, palette.border_width,
                                palette.border);
}

void frame::describe_accessibility(accessible_description& description) const
{
    pane::describe_accessibility(description);
    description.role = accessible_role::grouping;
}

} // namespace circle
