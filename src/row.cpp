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
        }
        set_content_width(x + *right_padding);
        return;
    }

    item_ptr before{};
    for (auto& child : children())
    {
        if (!child || !takes_part(*child))
        {
            continue;
        }

        class anchors& anch = child->anchors;
        anch.clear_horizontal();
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
        apply_cross_padding(*child, *top_padding, false);

        before = child;
    }
}

} // namespace circle