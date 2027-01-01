#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/transition.hpp>

#include <map>
#include <memory>
#include <optional>
#include <vector>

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
    // Observed transitions, as QML populate/add/move: populate for children
    // present at the first positioning, add for later children, move for
    // children whose position changes. Keep the transition owners alive.
    property<tracking_ptr<transition>> populate_transition;
    property<tracking_ptr<transition>> add_transition;
    property<tracking_ptr<transition>> move_transition;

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

    // Places a child whose left-to-right left edge is `x` (including
    // left_padding) according to layout_direction.
    void place_horizontally(item& child, unit x);
    // QQuickColumn/QQuickRow: the cross-axis coordinate stays the child's own;
    // only a change of the padding moves it, by the change.
    void apply_cross_padding(item& child, unit padding, bool horizontal);
    // QQuickBasePositioner skips invisible children and children whose width
    // or height is exactly zero: they get no position and no spacing. A
    // negative size takes part.
    static bool takes_part(const item& child)
    {
        return detail::explicitly_visible(child) && *child.width != 0 &&
               *child.height != 0;
    }
    bool mirrored() const { return *layout_direction == right_to_left; }
    // Content dimensions exclude skipped children and cross-axis offsets.
    void set_content_width(unit width) { content_width_ = width; }
    void set_content_height(unit height) { content_height_ = height; }

private:
    struct child_state
    {
        item_ptr child;
        std::shared_ptr<transition_playback> playback;
    };

    void run_transitions(const std::vector<std::pair<item_ptr, rect>>& before);

    std::optional<unit> content_width_;
    std::optional<unit> content_height_;
    std::vector<child_state> positioned_;
    std::map<const item*, unit> applied_cross_padding_;
    bool populated_{false};
    bool repositioning_{false};
};

} // namespace circle
