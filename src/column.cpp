#include <circle/column.hpp>

namespace circle {

void column::reposition()
{
    item_ptr before{};
    for (auto& child : children())
    {
        if (!child || !child->visible)
        {
            continue;
        }

        class anchors& anch = child->anchors;
        if (before)
        {
            anch.set_top(before, anchors::bottom);
            anch.top_margin = BIND_EQ(spacing);
        }
        else
        {
            anch.set_top(tracking_from(this), anchors::top);
            anch.top_margin = BIND_EQ(top_padding);
        }
        anch.set_left(tracking_from(this), anchors::left);
        anch.left_margin = BIND_EQ(left_padding);
        anch.right_margin = BIND_EQ(right_padding);
        anch.bottom_margin = BIND_EQ(bottom_padding);

        before = child;
    }
}

} // namespace circle