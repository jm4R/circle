#pragma once

#include <circle/export.hpp>

#include <circle/item_view.hpp>

namespace circle {

class CIRCLE_API grid_view_base : public item_view_base
{
public:
    enum flow_t
    {
        flow_left_to_right,
        flow_top_to_bottom
    };

public: /*properties*/
    // Delegates keep their own size; the cells only place them.
    property<unit> cell_width{100};
    property<unit> cell_height{100};
    // Direction of the rows of the model. The view scrolls across it.
    property<flow_t> flow{flow_left_to_right};

public:
    ~grid_view_base() override;

    void move_current_index_left();
    void move_current_index_right();
    void move_current_index_up();
    void move_current_index_down();

protected:
    grid_view_base();

    bool navigate(key_code key) override;
    void update_lanes() override;
    unit fixed_row_size() const override;

private:
    void step_within_line(int step);
    void step_by_line(int step);
};

// Shows the rows of a model in cells of equal size, like QML GridView.
template <typename T>
class grid_view : public detail::item_view<T, grid_view_base>
{
};

} // namespace circle
