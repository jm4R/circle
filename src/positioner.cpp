#include <circle/positioner.hpp>

namespace circle {

positioner::positioner()
{
    padding.value_changed().connect([this](unit val) {
        left_padding = val;
        right_padding = val;
        top_padding = val;
        bottom_padding = val;
    });

    auto schedule = [this] {
        // The moves we perform in reposition() are not a reason to reposition
        // again; without this every layout pass would arm a redundant one.
        if (!repositioning_)
        {
            set_polish_needed();
        }
    };
    children_changed.connect(schedule);
    child_visibility_changed.connect(schedule);
    child_geometry_changed.connect(schedule);
    spacing.value_changed().connect(schedule);
    top_padding.value_changed().connect(schedule);
    left_padding.value_changed().connect(schedule);
    right_padding.value_changed().connect(schedule);
    bottom_padding.value_changed().connect(schedule);
    layout_direction.value_changed().connect(schedule);
}

void positioner::place_horizontally(item& child, unit x)
{
    auto& child_anchors = child.anchors;
    const auto parent = tracking_from(this);
    // Switching direction must not leave the other horizontal anchor behind.
    child_anchors.clear();
    if (mirrored())
    {
        child_anchors.set_right(parent, anchors::right);
        child_anchors.right_margin = x - *left_padding + *right_padding;
    }
    else
    {
        child_anchors.set_left(parent, anchors::left);
        child_anchors.left_margin = x;
    }
}

void positioner::force_layout()
{
    ensure_polished();
}

void positioner::polish()
{
    repositioning_ = true;
    content_width_.reset();
    reposition();
    repositioning_ = false;

    // Outside the guard on purpose: growing changes our own size, and children
    // anchored to us legitimately need another pass because of it.
    implicit_width = content_width_ ? *content_width_ : *children_width;
    implicit_height = children_height;
    positioning_complete();
}

} // namespace circle
