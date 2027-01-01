#include <circle/grid_view.hpp>

#include <algorithm>
#include <cmath>

namespace circle {

grid_view_base::grid_view_base()
{
    const auto relayout = [this] {
        set_fixed_row_size(fixed_row_size());
        refresh();
    };
    cell_width.value_changed() += relayout;
    cell_height.value_changed() += relayout;
    flow.value_changed() += [this, relayout](flow_t value) {
        set_vertical(value == flow_left_to_right);
        relayout();
    };
    set_fixed_row_size(fixed_row_size());
    update_lanes();
}

grid_view_base::~grid_view_base() = default;

unit grid_view_base::fixed_row_size() const
{
    return std::max(unit{1}, is_vertical() ? *cell_height : *cell_width);
}

void grid_view_base::update_lanes()
{
    const unit lane =
        std::max(unit{1}, is_vertical() ? *cell_width : *cell_height);
    const unit room = is_vertical() ? *width : *height;
    set_lanes(static_cast<int>(std::floor(room / lane)), lane);
}

void grid_view_base::step_within_line(int step)
{
    step_to(*current_index + step, step > 0 ? 0 : *count - 1);
}

void grid_view_base::step_by_line(int step)
{
    step_to(*current_index + step * lanes(), step > 0 ? 0 : *count - 1);
}

void grid_view_base::move_current_index_left()
{
    is_vertical() ? step_within_line(-1) : step_by_line(-1);
}

void grid_view_base::move_current_index_right()
{
    is_vertical() ? step_within_line(1) : step_by_line(1);
}

void grid_view_base::move_current_index_up()
{
    is_vertical() ? step_by_line(-1) : step_within_line(-1);
}

void grid_view_base::move_current_index_down()
{
    is_vertical() ? step_by_line(1) : step_within_line(1);
}

bool grid_view_base::navigate(key_code key)
{
    switch (key)
    {
    case key_code::left:
        move_current_index_left();
        return true;
    case key_code::right:
        move_current_index_right();
        return true;
    case key_code::up:
        move_current_index_up();
        return true;
    case key_code::down:
        move_current_index_down();
        return true;
    default:
        return false;
    }
}

} // namespace circle
