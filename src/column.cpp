#include <circle/column.hpp>

#include <algorithm>

namespace circle {

void column::reposition()
{
    unit y = *top_padding;
    unit widest{};
    bool first = true;
    for (auto& child : children())
    {
        if (!child || !takes_part(*child))
        {
            continue;
        }
        if (!first)
        {
            y += *spacing;
        }
        first = false;
        child->y = y;
        apply_cross_padding(*child, *left_padding, true);
        y += *child->height;
        widest = std::max(widest, *child->width);
    }
    set_content_width(*left_padding + widest + *right_padding);
    set_content_height(y + *bottom_padding);
}

} // namespace circle
