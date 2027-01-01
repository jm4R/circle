#pragma once

#include <circle/export.hpp>

#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>

#include <optional>

namespace circle {

using item_ptr = circle::tracking_ptr<item>;

class CIRCLE_API anchors
{
public: /*properties*/
    property<unit> left_margin;
    property<unit> right_margin;
    property<unit> top_margin;
    property<unit> bottom_margin;
    property<unit> margins;
    property<unit> horizontal_center_offset;
    property<unit> vertical_center_offset;
    property<unit> baseline_offset;
    // Rounds half of this item's width and height, so its center line and
    // anything centered on it land on whole pixels.
    property<bool> align_when_centered{true};

public:
    enum horizontal_mode
    {
        left,
        horizontal_center,
        right
    };

    enum vertical_mode
    {
        top,
        vertical_center,
        bottom,
        baseline
    };

    anchors(item_ptr parent);

    anchors(const anchors&) = delete;
    anchors& operator=(const anchors) = delete;
    anchors(anchors&&) = delete;
    anchors& operator=(anchors&&) = delete;

    signal<>& horizontal_changed() { return horizontal_changed_; }
    signal<>& vertical_changed() { return vertical_changed_; }

    // horizontal
    void set(horizontal_mode destination_anchor, item_ptr source_item,
             horizontal_mode source_anchor);
    void set_left(item_ptr source_item, horizontal_mode source_anchor);
    void set_horizontal_center(item_ptr source_item,
                               horizontal_mode source_anchor);
    void set_right(item_ptr source_item, horizontal_mode source_anchor);

    // vertical
    void set(vertical_mode destination_anchor, item_ptr source_item,
             vertical_mode source_anchor);
    void set_top(item_ptr source_item, vertical_mode source_anchor);
    void set_vertical_center(item_ptr source_item, vertical_mode source_anchor);
    void set_bottom(item_ptr source_item, vertical_mode source_anchor);
    // Cannot be combined with another vertical anchor.
    void set_baseline(item_ptr source_item, vertical_mode source_anchor);

    // convenience anchors
    void fill(item_ptr source_item);
    void center_in(item_ptr source_item);

    void clear();
    // Like assigning undefined to a QML anchor line: drops the anchors of one
    // axis and leaves the other axis alone.
    void clear_horizontal();
    void clear_vertical();

private:
    friend class mouse_area;
    friend class item;
    enum class target_relation
    {
        parent,
        sibling,
        external_parent,
        invalid
    };

    void recalculate_horizontal();
    void recalculate_vertical();

private:
    struct horizontal_entry
    {
        item_ptr item;
        horizontal_mode mode;
        // Keeps the subscription to source item's horizontal_changed alive.
        // Re-assigning or clearing the entry disconnects the previous one.
        scoped_connection conn;
        mutable bool reported_invalid{};

        void reset()
        {
            conn.disconnect();
            item = {};
            reported_invalid = false;
        }
    };

    struct vertical_entry
    {
        item_ptr item;
        vertical_mode mode;
        scoped_connection conn;
        // Only while the entry uses the source item's baseline.
        scoped_connection baseline_conn;
        mutable bool reported_invalid{};

        void reset()
        {
            conn.disconnect();
            baseline_conn.disconnect();
            item = {};
            reported_invalid = false;
        }
    };

    void set_vertical_entry(vertical_entry& entry, item_ptr source_item,
                            vertical_mode source_anchor);
    target_relation classify_target(const item_ptr& item) const;
    bool accepts_target(const item_ptr& source_item, bool conflicting) const;
    void report_invalid_target(bool& reported) const;
    // Empty when the target is no longer a parent or sibling.
    std::optional<unit> calc_x(const horizontal_entry& entry) const;
    std::optional<unit> calc_y(const vertical_entry& entry) const;
    bool overrides_x() const;
    bool overrides_y() const;
    bool overrides_width() const;
    bool overrides_height() const;
    bool x_depends_on_width() const;
    bool y_depends_on_height() const;

    // values with margins included, relative to parent; empty when a target
    // they need is invalid, so the item keeps its current value
    std::optional<unit> calc_x() const;
    std::optional<unit> calc_y() const;
    std::optional<unit> calc_width() const;
    std::optional<unit> calc_height() const;

private:
    item_ptr item_;
    bool propagating_margins_{};
    int horizontal_depth_{};
    int vertical_depth_{};
    bool explicit_left_margin_{};
    bool explicit_right_margin_{};
    bool explicit_top_margin_{};
    bool explicit_bottom_margin_{};

    horizontal_entry left_;
    horizontal_entry horizontal_center_;
    horizontal_entry right_;

    vertical_entry top_;
    vertical_entry vertical_center_;
    vertical_entry bottom_;
    vertical_entry baseline_;
    scoped_connection own_baseline_conn_;

    signal<> horizontal_changed_;
    signal<> vertical_changed_;
};

} // namespace circle
