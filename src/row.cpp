#include <circle/row.hpp>

#include <algorithm>

namespace circle {

void row::reposition()
{
    unit x = *left_padding;
    unit tallest{};
    bool first = true;
    for (auto& child : children())
    {
        if (!child || !takes_part(*child))
        {
            continue;
        }
        if (!first)
        {
            x += *spacing;
        }
        first = false;
        place_horizontally(*child, x);
        apply_cross_padding(*child, *top_padding, false);
        x += *child->width;
        tallest = std::max(tallest, *child->height);
    }
    set_content_width(x + *right_padding);
    set_content_height(*top_padding + tallest + *bottom_padding);
}

} // namespace circle
