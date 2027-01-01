#include <circle/linear_layout.hpp>

#include "private/layout_allocation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace circle {
namespace {

constexpr unit unbounded = std::numeric_limits<unit>::max() / 4;

unit lower_hint(unit value)
{
    return value < 0 ? unit{0} : value;
}

unit preferred_hint(unit value, unit implicit)
{
    return value < 0 ? std::max(unit{0}, detail::ceil_to_pixel(implicit))
                     : value;
}

unit upper_hint(unit value)
{
    return value < 0 ? unbounded : value;
}

unit bounded(unit value, unit minimum, unit maximum)
{
    return std::clamp(value, minimum, std::max(minimum, maximum));
}

bool has_alignment(std::uint32_t value, std::uint32_t flag)
{
    return (value & static_cast<std::uint32_t>(flag)) != 0;
}

} // namespace

struct linear_layout::entry
{
    item_ptr child;
    unit main_min{};
    unit main_preferred{};
    unit main_max{unbounded};
    unit cross_min{};
    unit cross_preferred{};
    unit cross_max{unbounded};
    unit main_before{};
    unit main_after{};
    unit cross_before{};
    unit cross_after{};
    unit main_size{};
    unit cell_size{};
    unit main_cell_min{};
    unit main_cell_preferred{};
    unit main_cell_max{};
    unit cross_cell_min{};
    unit cross_cell_preferred{};
    unit cross_cell_max{};
    int stretch{-1};
    bool fill_main{};
    bool fill_cross{};
    // Placed by its baseline within the row.
    bool on_baseline{};
    std::uint32_t alignment{};
};

linear_layout::linear_layout(orientation direction) : orientation_{direction}
{
    layout().fill_width = true;
    layout().fill_height = true;

    auto schedule = [this] { schedule_layout(); };
    children_changed.connect(schedule);
    child_visibility_changed.connect(schedule);
    child_geometry_changed.connect(schedule);
    width.value_changed().connect(schedule);
    height.value_changed().connect(schedule);
    spacing.value_changed().connect(schedule);
    layout_direction.value_changed().connect(schedule);
    uniform_cell_sizes.value_changed().connect(schedule);
    set_polish_needed();
}

void linear_layout::schedule_layout()
{
    if (!arranging_)
    {
        set_polish_needed();
    }
}

void linear_layout::child_hints_changed()
{
    // A child re-measured while we arrange it (text wrapping to the width we
    // just gave it) needs another pass, unlike our own geometry writes.
    if (arranging_)
    {
        hints_changed_while_arranging_ = true;
    }
    else
    {
        set_polish_needed();
    }
}

void linear_layout::observe_children()
{
    std::erase_if(observed_children_, [this](const observation& value) {
        return !value.child || value.child->parent() != this;
    });

    for (const auto& child : children())
    {
        if (!child ||
            std::ranges::find(observed_children_, child, &observation::child) !=
                observed_children_.end())
        {
            continue;
        }

        auto changed = [self = item::tracking_from(this), child] {
            if (self && child && child->parent() == self)
            {
                self->child_hints_changed();
            }
        };
        observed_children_.push_back(
            {child, child->implicit_width.value_changed().connect(changed),
             child->implicit_height.value_changed().connect(changed),
             child->layout().changed().connect(changed),
             child->baseline_offset.value_changed().connect(changed)});
    }
}

void linear_layout::polish()
{
    observe_children();
    arranging_ = true;
    update_layout();
    arranging_ = false;
    if (std::exchange(hints_changed_while_arranging_, false))
    {
        set_polish_needed();
    }
}

void linear_layout::update_layout()
{
    const bool horizontal = orientation_ == orientation::horizontal;
    std::vector<entry> entries;

    for (auto& child : children())
    {
        if (!child || !detail::explicitly_visible(*child))
        {
            continue;
        }

        auto& hints = child->layout();
        entry value;
        value.child = child;

        const unit implicit_main =
            horizontal ? *child->implicit_width : *child->implicit_height;
        const unit implicit_cross =
            horizontal ? *child->implicit_height : *child->implicit_width;
        const unit min_main = horizontal ? hints.effective_minimum_width()
                                         : hints.effective_minimum_height();
        const unit preferred_main =
            horizontal ? *hints.preferred_width : *hints.preferred_height;
        const unit max_main = horizontal ? hints.effective_maximum_width()
                                         : hints.effective_maximum_height();
        const unit min_cross = horizontal ? hints.effective_minimum_height()
                                          : hints.effective_minimum_width();
        const unit preferred_cross =
            horizontal ? *hints.preferred_height : *hints.preferred_width;
        const unit max_cross = horizontal ? hints.effective_maximum_height()
                                          : hints.effective_maximum_width();

        value.main_min = lower_hint(min_main);
        value.main_max = upper_hint(max_main);
        value.main_preferred =
            bounded(preferred_hint(preferred_main, implicit_main),
                    value.main_min, value.main_max);
        value.cross_min = lower_hint(min_cross);
        value.cross_max = upper_hint(max_cross);
        value.cross_preferred =
            bounded(preferred_hint(preferred_cross, implicit_cross),
                    value.cross_min, value.cross_max);
        value.main_before = horizontal ? hints.effective_left_margin()
                                       : hints.effective_top_margin();
        value.main_after = horizontal ? hints.effective_right_margin()
                                      : hints.effective_bottom_margin();
        value.cross_before = horizontal ? hints.effective_top_margin()
                                        : hints.effective_left_margin();
        value.cross_after = horizontal ? hints.effective_bottom_margin()
                                       : hints.effective_right_margin();
        value.fill_main = horizontal ? *hints.fill_width : *hints.fill_height;
        value.fill_cross = horizontal ? *hints.fill_height : *hints.fill_width;
        value.stretch = horizontal ? *hints.horizontal_stretch_factor
                                   : *hints.vertical_stretch_factor;
        value.alignment = *hints.alignment;
        value.on_baseline =
            horizontal && detail::aligns_baseline(value.alignment);
        value.main_size = value.main_preferred;
        entries.push_back(std::move(value));
    }

    // Qt Quick Layouts round each cell's minimum up to whole pixels so that
    // snapping never squeezes a child; the preferred and maximum follow it.
    const auto cell_hints = [](unit minimum, unit preferred, unit maximum,
                               unit margins) {
        const unit lower = detail::ceil_to_pixel(minimum + margins);
        const unit upper =
            std::max(lower, std::min(unbounded, maximum + margins));
        return std::array<unit, 3>{
            lower, bounded(preferred + margins, lower, upper), upper};
    };
    for (auto& value : entries)
    {
        const auto main = cell_hints(
            value.fill_main ? value.main_min : value.main_preferred,
            value.main_preferred,
            value.fill_main ? std::max(value.main_min, value.main_max)
                            : value.main_preferred,
            value.main_before + value.main_after);
        value.main_cell_min = main[0];
        value.main_cell_preferred = main[1];
        value.main_cell_max = main[2];
        const auto cross = cell_hints(
            value.fill_cross ? value.cross_min : value.cross_preferred,
            value.cross_preferred,
            value.fill_cross ? std::max(value.cross_min, value.cross_max)
                             : value.cross_preferred,
            value.cross_before + value.cross_after);
        value.cross_cell_min = cross[0];
        value.cross_cell_preferred = cross[1];
        value.cross_cell_max = cross[2];
    }

    const unit gaps =
        entries.empty() ? unit{0} : *spacing * (entries.size() - 1);
    unit implicit_main = gaps;
    unit minimum_main = gaps;
    unit maximum_main = entries.empty() ? unbounded : gaps;
    unit implicit_cross{};
    unit minimum_cross{};
    unit maximum_cross = entries.empty() ? unbounded : unit{0};
    unit uniform_preferred_sum{};
    unit uniform_minimum{};
    unit uniform_maximum = unbounded;
    for (const auto& value : entries)
    {
        implicit_main += value.main_cell_preferred;
        minimum_main += value.main_cell_min;
        maximum_main = std::min(unbounded, maximum_main + value.main_cell_max);
        implicit_cross = std::max(implicit_cross, value.cross_cell_preferred);
        minimum_cross = std::max(minimum_cross, value.cross_cell_min);
        maximum_cross = std::max(maximum_cross, value.cross_cell_max);
        uniform_preferred_sum += value.main_cell_preferred;
        uniform_minimum = std::max(uniform_minimum, value.main_cell_min);
        uniform_maximum = std::min(uniform_maximum, value.main_cell_max);
    }
    // As in Qt Quick Layouts, items on the baseline make the row as high as the
    // part above it and the part below it need together.
    detail::baseline_extent baseline_minimum;
    detail::baseline_extent baseline_preferred;
    for (const auto& value : entries)
    {
        if (value.on_baseline)
        {
            baseline_minimum.add(*value.child->baseline_offset,
                                 value.cross_cell_min);
            baseline_preferred.add(*value.child->baseline_offset,
                                   value.cross_cell_preferred);
        }
    }
    minimum_cross = std::max(minimum_cross, baseline_minimum.size());
    implicit_cross =
        std::max({implicit_cross, minimum_cross, baseline_preferred.size()});
    maximum_cross = std::max(maximum_cross, minimum_cross);
    if (*uniform_cell_sizes && !entries.empty())
    {
        uniform_maximum = std::max(uniform_minimum, uniform_maximum);
        const unit count = static_cast<unit>(entries.size());
        const unit preferred = bounded(uniform_preferred_sum / count,
                                       uniform_minimum, uniform_maximum);
        implicit_main = preferred * count + gaps;
        minimum_main = uniform_minimum * count + gaps;
        maximum_main = uniform_maximum >= unbounded
                           ? unbounded
                           : uniform_maximum * count + gaps;
    }
    const auto derived = [](unit value) {
        return value >= unbounded ? unit{-1} : value;
    };
    if (horizontal)
    {
        layout().set_derived_minimum(minimum_main, minimum_cross);
        layout().set_derived_maximum(derived(maximum_main),
                                     derived(maximum_cross));
    }
    else
    {
        layout().set_derived_minimum(minimum_cross, minimum_main);
        layout().set_derived_maximum(derived(maximum_cross),
                                     derived(maximum_main));
    }

    if (horizontal)
    {
        implicit_width = implicit_main;
        implicit_height = implicit_cross;
    }
    else
    {
        implicit_width = implicit_cross;
        implicit_height = implicit_main;
    }
    // Qt Quick Layouts rearrange only at a valid (non-negative) size; the
    // children keep their geometry otherwise.
    if (*width < 0 || *height < 0)
    {
        return;
    }

    const unit available_main = horizontal ? *width : *height;
    // Like Qt Quick Layouts, a layout narrower than its minimum arranges its
    // children in the minimum cross size and lets them overflow together.
    const unit available_cross =
        std::max(minimum_cross,
                 static_cast<unit>(detail::snap_to_pixel(
                     std::max(horizontal ? *height : *width, minimum_cross))));

    // Right to left mirrors the cells around the layout's own cross size, so
    // an overflow goes left.
    const unit mirror_cross =
        static_cast<unit>(detail::snap_to_pixel(horizontal ? *height : *width));

    std::vector<detail::layout_axis_cell> cells;
    cells.reserve(entries.size());
    if (*uniform_cell_sizes && !entries.empty())
    {
        const unit count = static_cast<unit>(entries.size());
        const unit uniform_cell =
            std::max(uniform_minimum, (available_main - gaps) / count);
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            cells.push_back(
                {uniform_minimum, uniform_cell, uniform_cell, uniform_cell, 0});
        }
    }
    else
    {
        for (const auto& value : entries)
        {
            cells.push_back({value.main_cell_min, value.main_cell_preferred,
                             value.main_cell_max, 0,
                             value.stretch == 0 ? -1 : value.stretch});
        }
        detail::allocate_layout_axis(cells, available_main - gaps);
    }
    const auto cell_positions =
        detail::snap_layout_axis(cells, *spacing, available_main);
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        auto& value = entries[i];
        value.cell_size = static_cast<unit>(cells[i].extent);
        const unit content =
            value.cell_size - value.main_before - value.main_after;
        if (*uniform_cell_sizes)
        {
            const unit maximum = value.fill_main
                                     ? std::max(value.main_min, value.main_max)
                                     : value.main_preferred;
            value.main_size = std::min(std::max(unit{0}, content), maximum);
        }
        else
        {
            value.main_size = value.fill_main ? bounded(content, value.main_min,
                                                        value.main_max)
                                              : value.main_preferred;
        }
    }

    auto place_cross = [&](entry& value, unit size) {
        if (value.on_baseline)
        {
            value.child->y = baseline_minimum.position_within(available_cross) -
                             *value.child->baseline_offset + value.cross_before;
            value.child->height =
                value.fill_cross ? value.cross_min : value.cross_preferred;
            value.child->width = size;
            return;
        }
        const unit extent = std::max(
            unit{0}, available_cross - value.cross_before - value.cross_after);
        const unit child_size =
            value.fill_cross ? bounded(extent, value.cross_min, value.cross_max)
                             : value.cross_preferred;
        unit offset{};
        if (horizontal)
        {
            if (has_alignment(value.alignment, align_bottom))
            {
                offset = extent - child_size;
            }
            else if (!has_alignment(value.alignment, align_top))
            {
                offset = (extent - child_size) / unit{2};
            }
            value.child->y = static_cast<unit>(detail::snap_to_pixel(offset)) +
                             value.cross_before;
            value.child->height = child_size;
            value.child->width = size;
        }
        else
        {
            if (has_alignment(value.alignment, align_right))
            {
                offset = extent - child_size;
            }
            else if (has_alignment(value.alignment, align_hcenter))
            {
                offset = (extent - child_size) / unit{2};
            }
            offset = static_cast<unit>(detail::snap_to_pixel(offset));
            // Right to left mirrors the whole cell, explicit alignment
            // included; the left margin stays on the left of the child.
            value.child->x =
                *layout_direction == right_to_left
                    ? mirror_cross - offset - child_size - value.cross_after
                    : offset + value.cross_before;
            value.child->width = child_size;
            value.child->height = size;
        }
    };

    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        auto& value = entries[i];
        value.child->anchors.clear();
        const unit slack = value.cell_size - value.main_before -
                           value.main_after - value.main_size;
        unit offset{};
        if (has_alignment(value.alignment, horizontal
                                               ? std::uint32_t{align_right}
                                               : std::uint32_t{align_bottom}))
        {
            offset = slack;
        }
        else if (horizontal ? has_alignment(value.alignment, align_hcenter)
                            : !has_alignment(value.alignment, align_top))
        {
            offset = slack / 2;
        }
        unit position = static_cast<unit>(
                            detail::snap_to_pixel(cell_positions[i] + offset)) +
                        value.main_before;
        if (horizontal && *layout_direction == right_to_left)
        {
            position = available_main - position - value.main_size +
                       value.main_before - value.main_after;
        }
        if (horizontal)
        {
            value.child->x = position;
        }
        else
        {
            value.child->y = position;
        }
        place_cross(value, value.main_size);
    }
}

} // namespace circle
