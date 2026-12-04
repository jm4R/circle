#include <circle/layout.hpp>

#include <algorithm>

namespace circle {
namespace {

unit effective_margin(unit side, unit all)
{
    return std::max(unit{0}, side >= 0 ? side : all);
}

unit effective_maximum(unit explicit_maximum, unit derived_maximum,
                       unit explicit_preferred, unit explicit_minimum)
{
    if (explicit_maximum >= 0)
    {
        return explicit_maximum;
    }
    if (derived_maximum < 0)
    {
        return derived_maximum;
    }
    return std::max({derived_maximum, explicit_preferred, explicit_minimum});
}

// An explicit maximum smaller than an explicit minimum wins. An explicit
// preferred or maximum size caps a derived minimum, so a nested layout given a
// preferred size narrower than its content keeps that size and lets the
// content overflow, as Qt Quick Layouts do.
unit effective_minimum(unit explicit_minimum, unit derived_minimum,
                       unit explicit_preferred, unit explicit_maximum,
                       unit effective_maximum)
{
    if (explicit_minimum >= 0)
    {
        return explicit_maximum >= 0
                   ? std::min(explicit_minimum, explicit_maximum)
                   : explicit_minimum;
    }
    unit result = derived_minimum;
    if (explicit_preferred >= 0)
    {
        result = std::min(result, explicit_preferred);
    }
    if (effective_maximum >= 0)
    {
        result = std::min(result, effective_maximum);
    }
    return result;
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

unit layout_attached::effective_minimum_width() const
{
    return effective_minimum(*minimum_width, derived_minimum_width_,
                             *preferred_width, *maximum_width,
                             effective_maximum_width());
}

unit layout_attached::effective_minimum_height() const
{
    return effective_minimum(*minimum_height, derived_minimum_height_,
                             *preferred_height, *maximum_height,
                             effective_maximum_height());
}

void layout_attached::set_derived_minimum(unit width, unit height)
{
    width = std::max(unit{0}, width);
    height = std::max(unit{0}, height);
    if (width == derived_minimum_width_ && height == derived_minimum_height_)
    {
        return;
    }
    derived_minimum_width_ = width;
    derived_minimum_height_ = height;
    changed_();
}

unit layout_attached::effective_maximum_width() const
{
    return effective_maximum(*maximum_width, derived_maximum_width_,
                             *preferred_width, *minimum_width);
}

unit layout_attached::effective_maximum_height() const
{
    return effective_maximum(*maximum_height, derived_maximum_height_,
                             *preferred_height, *minimum_height);
}

void layout_attached::set_derived_maximum(unit width, unit height)
{
    if (width == derived_maximum_width_ && height == derived_maximum_height_)
    {
        return;
    }
    derived_maximum_width_ = width;
    derived_maximum_height_ = height;
    changed_();
}

} // namespace circle
