#include <circle/column.hpp>

namespace circle {

void column::reposition()
{
    item_ptr before{};
    for (auto& child : children())
    {
        if (!child || !takes_part(*child))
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
        apply_cross_padding(*child, *left_padding, true);

        before = child;
    }
}

} // namespace circle