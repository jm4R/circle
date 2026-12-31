#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

#include <vector>

namespace circle {

// Shared size-negotiating engine for RowLayout and ColumnLayout. Unlike a
// positioner, a layout owns both the position and size of visible children.
class CIRCLE_API linear_layout : public item
{
public:
    enum layout_direction_t
    {
        left_to_right,
        right_to_left
    };

public: /*properties*/
    property<unit> spacing{5};
    property<layout_direction_t> layout_direction{left_to_right};
    property<bool> uniform_cell_sizes{false};

protected:
    enum class axis
    {
        horizontal,
        vertical
    };

    explicit linear_layout(axis direction);
    void polish() final;

private:
    struct entry;

    void schedule_layout();
    void child_hints_changed();
    void observe_children();
    void update_layout();

    axis axis_;
    bool arranging_{};
    bool hints_changed_while_arranging_{};
    struct observation
    {
        item_ptr child;
        scoped_connection width_changed;
        scoped_connection height_changed;
        scoped_connection hints_changed;
        scoped_connection baseline_changed;
    };
    std::vector<observation> observed_children_;
};

} // namespace circle
