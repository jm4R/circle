#include <circle/shape_path.hpp>

namespace circle {

shape_path::shape_path(unit x, unit y,
                       std::initializer_list<path_element> elements)
    : start_x{x}, start_y{y}, elements_{elements}
{
}
shape_path& shape_path::add(path_line element)
{
    elements_.emplace_back(std::move(element));
    return *this;
}

shape_path& shape_path::add(path_angle_arc element)
{
    elements_.emplace_back(std::move(element));
    return *this;
}


bool shape_path::operator==(const shape_path& other) const
{
    return start_x == other.start_x && start_y == other.start_y &&
           fill_color == other.fill_color &&
           fill_gradient == other.fill_gradient &&
           stroke_color == other.stroke_color &&
           stroke_width == other.stroke_width && fill_rule == other.fill_rule &&
           cap_style == other.cap_style && join_style == other.join_style &&
           miter_limit == other.miter_limit &&
           stroke_style == other.stroke_style &&
           dash_offset == other.dash_offset &&
           dash_pattern == other.dash_pattern && elements_ == other.elements_;
}

} // namespace circle
