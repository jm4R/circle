#include <circle/layout.hpp>

#include <algorithm>

namespace circle {
namespace {

unit effective_margin(unit side, unit all)
{
    return std::max(unit{0}, side >= 0 ? side : all);
}

} // namespace

layout_attached::layout_attached()
{
    auto notify = [this] { changed_(); };
    alignment.value_changed().connect(notify);
    fill_width.value_changed().connect(notify);
    fill_height.value_changed().connect(notify);
    minimum_width.value_changed().connect(notify);
    minimum_height.value_changed().connect(notify);
    preferred_width.value_changed().connect(notify);
    preferred_height.value_changed().connect(notify);
    maximum_width.value_changed().connect(notify);
    maximum_height.value_changed().connect(notify);
    margins.value_changed().connect(notify);
    left_margin.value_changed().connect(notify);
    top_margin.value_changed().connect(notify);
    right_margin.value_changed().connect(notify);
    bottom_margin.value_changed().connect(notify);
    horizontal_stretch_factor.value_changed().connect(notify);
    vertical_stretch_factor.value_changed().connect(notify);
    row.value_changed().connect(notify);
    column.value_changed().connect(notify);
    row_span.value_changed().connect(notify);
    column_span.value_changed().connect(notify);
}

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
