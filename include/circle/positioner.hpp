#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

#include <optional>

namespace circle {

// Base for items that arrange children in a fixed pattern, mirroring QML's
// positioners (Row, Column, Grid, Flow). Only places children; does not
// negotiate their sizes.
class CIRCLE_API positioner : public item
{
public:
    enum layout_direction_t
    {
        left_to_right,
        right_to_left
    };

public: /*properties*/
    property<unit> spacing;
    property<unit> top_padding;
    property<unit> left_padding;
    property<unit> right_padding;
    property<unit> bottom_padding;
    property<unit> padding;
    // Row, Grid and Flow place children from the right edge when
    // right_to_left; Column ignores it, as in QML.
    property<layout_direction_t> layout_direction{left_to_right};

public: /*signals*/
    signal<> positioning_complete;

public:
    void force_layout();

protected:
    positioner();

    // Places the visible children. Must be idempotent: re-run in full on
    // every relevant change. Invisible children take no space, as in QML.
    virtual void reposition() = 0;

    void polish() final;

    // Anchors a child whose left-to-right left edge is `x` (including
    // left_padding) according to layout_direction.
    void place_horizontally(item& child, unit x);
    bool mirrored() const { return *layout_direction == right_to_left; }
    // Implicit width reported instead of the children's extent; right-to-left
    // placement depends on the positioner's width, so it cannot be derived
    // from the children.
    void set_content_width(unit width) { content_width_ = width; }

private:
    std::optional<unit> content_width_;
    bool repositioning_{false};
};

} // namespace circle
