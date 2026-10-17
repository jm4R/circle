#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

namespace circle {

// Base for items that arrange children in a fixed pattern, mirroring QML's
// positioners (Row, Column, Grid, Flow). Only places children; does not
// negotiate their sizes.
class CIRCLE_API positioner : public item
{
public: /*properties*/
    property<unit> spacing;
    property<unit> top_padding;
    property<unit> left_padding;
    property<unit> right_padding;
    property<unit> bottom_padding;
    property<unit> padding;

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

private:
    bool repositioning_{false};
};

} // namespace circle
