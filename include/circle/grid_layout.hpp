#pragma once

#include <circle/export.hpp>

#include <circle/linear_layout.hpp>

namespace circle {
class CIRCLE_API grid_layout : public item
{
public:
    enum flow_t
    {
        left_to_right,
        top_to_bottom
    };
    property<int> columns{-1};
    property<int> rows{-1};
    property<unit> column_spacing{5};
    property<unit> row_spacing{5};
    property<flow_t> flow{left_to_right};
    property<linear_layout::layout_direction_t> layout_direction{
        linear_layout::left_to_right};
    property<bool> uniform_cell_widths{false};
    property<bool> uniform_cell_heights{false};
    grid_layout();

protected:
    void polish() override;

private:
    void schedule();
    struct observation
    {
        item_ptr child;
        std::vector<scoped_connection> connections;
    };
    std::vector<observation> observed_;
    bool arranging_{};
    bool hints_changed_while_arranging_{};
};
} // namespace circle
