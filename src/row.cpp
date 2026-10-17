#include <circle/row.hpp>

namespace circle {

void row::reposition()
{
    if (mirrored())
    {
        unit x = *left_padding;
        bool first = true;
        for (auto& child : children())
        {
            if (!child || !child->visible)
            {
                continue;
            }
            if (!first)
            {
                x += *spacing;
            }
            first = false;
            place_horizontally(*child, x);
            auto& anch = child->anchors;
            anch.set_top(tracking_from(this), anchors::top);
            anch.top_margin = BIND_EQ(top_padding);
            anch.bottom_margin = BIND_EQ(bottom_padding);
            x += *child->width;
        }
        set_content_width(x + *right_padding);
        return;
    }

    item_ptr before{};
    for (auto& child : children())
    {
        if (!child || !child->visible)
        {
            continue;
        }

        class anchors& anch = child->anchors;
        anch.clear();
        if (before)
        {
            anch.set_left(before, anchors::right);
            anch.left_margin = BIND_EQ(spacing);
        }
        else
        {
            anch.set_left(tracking_from(this), anchors::left);
            anch.left_margin = BIND_EQ(left_padding);
        }
        anch.set_top(tracking_from(this), anchors::top);
        anch.top_margin = BIND_EQ(top_padding);
        anch.bottom_margin = BIND_EQ(bottom_padding);
        anch.right_margin = BIND_EQ(right_padding);

        before = child;
    }
}

} // namespace circle