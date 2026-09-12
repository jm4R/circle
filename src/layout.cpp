#include <circle/layout.hpp>

#include <algorithm>

namespace circle {
namespace {

unit effective_margin(unit side, unit all)
{
    return std::max(unit{0}, side >= 0 ? side : all);
}

} // namespace

unit layout_attached::effective_left_margin() const
{
    return effective_margin(*left_margin, *margins);
}

unit layout_attached::effective_top_margin() const
{
    return effective_margin(*top_margin, *margins);
}

unit layout_attached::effective_right_margin() const
{
    return effective_margin(*right_margin, *margins);
}

unit layout_attached::effective_bottom_margin() const
{
    return effective_margin(*bottom_margin, *margins);
}

} // namespace circle
