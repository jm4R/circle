#include <circle/linear_layout.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace circle {
namespace {

constexpr unit unbounded = std::numeric_limits<unit>::max() / 4;
constexpr unit epsilon = 0.001f;

unit lower_hint(unit value)
{
    return value < 0 ? unit{0} : value;
}

unit preferred_hint(unit value, unit implicit)
{
    return value < 0 ? std::max(unit{0}, implicit) : value;
}

unit upper_hint(unit value)
{
    return value < 0 ? unbounded : value;
}

unit bounded(unit value, unit minimum, unit maximum)
{
    return std::clamp(value, minimum, std::max(minimum, maximum));
}

bool has_alignment(std::uint32_t value, alignment_flag flag)
{
    return (value & static_cast<std::uint32_t>(flag)) != 0;
}

struct axis_cell
{
    double minimum{}, preferred{}, maximum{}, extent{};
    int stretch{};
};

void allocate_cells(std::vector<axis_cell>& cells, double available)
{
    if (cells.empty())
    {
        return;
    }
    double minimum = 0, preferred = 0, maximum = 0, stretches = 0;
    for (const auto& cell : cells)
    {
        minimum += cell.minimum;
        preferred += cell.preferred;
        maximum += cell.maximum;
        stretches += std::max(0, cell.stretch);
    }
    available = std::max(available, minimum);
    std::vector<double> weights(cells.size());
    if (available < preferred)
    {
        const double available_growth = available - minimum;
        const double desired = preferred - minimum;
        double total = 0;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            const double room = cells[i].preferred - cells[i].minimum;
            weights[i] = available_growth > 0
                             ? room * std::pow(available_growth / desired,
                                               room / desired)
                             : 0;
            total += weights[i];
        }
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            cells[i].extent =
                cells[i].minimum +
                (total > 0 ? available_growth * weights[i] / total : 0);
        }
        return;
    }
    const bool past_maximum = available > maximum;
    const double base = past_maximum ? maximum : preferred;
    double remaining = available - base;
    std::vector<bool> pending(cells.size());
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        auto& cell = cells[i];
        cell.extent = past_maximum ? cell.maximum : cell.preferred;
        if (remaining <= 0)
        {
            continue;
        }
        if (stretches == 0)
        {
            weights[i] = cell.extent > 0 ? cell.extent : 1;
        }
        else if (cell.stretch == stretches)
        {
            weights[i] = 1;
        }
        else if (cell.stretch > 0)
        {
            // Qt eases into the stretch ratio from the preferred-size ratio.
            const double balance =
                std::max(cell.extent / cell.stretch,
                         (base - cell.extent) / (stretches - cell.stretch));
            const double horizon = 1.5 * stretches * balance - base;
            const double gain = 1.5 * cell.stretch * balance - cell.extent;
            const double progress =
                horizon > 0 ? std::min(1.0, remaining / horizon) : 1;
            weights[i] = horizon > 0 ? gain * progress * (2 - progress) : 1;
        }
        pending[i] =
            weights[i] > 0 && (past_maximum || cell.maximum > cell.extent);
    }
    for (std::size_t pass = 0; pass <= cells.size() && remaining > epsilon;
         ++pass)
    {
        double total = 0;
        for (std::size_t i = 0; i < cells.size(); ++i)
        {
            if (pending[i])
            {
                total += weights[i];
            }
        }
        if (total <= 0)
        {
            break;
        }
        const double proposed = remaining;
        bool capped = false;
        if (!past_maximum)
        {
            for (std::size_t i = 0; i < cells.size(); ++i)
            {
                if (!pending[i])
                {
                    continue;
                }
                const double capacity = cells[i].maximum - cells[i].extent;
                if (proposed * weights[i] / total >= capacity)
                {
                    remaining -= capacity;
                    cells[i].extent = cells[i].maximum;
                    pending[i] = false;
                    capped = true;
                }
            }
        }
        if (!capped)
        {
            for (std::size_t i = 0; i < cells.size(); ++i)
            {
                if (pending[i])
                {
                    cells[i].extent += remaining * weights[i] / total;
                }
            }
            remaining = 0;
        }
    }
    cells.back().extent += remaining;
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
    int stretch{-1};
    bool fill_main{};
    bool fill_cross{};
    std::uint32_t alignment{};
};

linear_layout::linear_layout(axis direction) : axis_{direction}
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
    observed_children_.erase(
        std::remove_if(observed_children_.begin(), observed_children_.end(),
                       [this](const auto& child) {
                           return !child || child->parent != this;
                       }),
        observed_children_.end());

    for (auto& child : children())
    {
        if (!child ||
            std::find(observed_children_.begin(), observed_children_.end(),
                      child) != observed_children_.end())
        {
            continue;
        }

        observed_children_.push_back(child);
        auto self = item::tracking_from(this);
        child->implicit_width.value_changed().connect([self, child]() mutable {
            if (self && child && child->parent == self)
            {
                self->child_hints_changed();
            }
        });
        child->implicit_height.value_changed().connect([self, child]() mutable {
            if (self && child && child->parent == self)
            {
                self->child_hints_changed();
            }
        });
        child->layout().changed().connect([self, child]() mutable {
            if (self && child && child->parent == self)
            {
                self->child_hints_changed();
            }
        });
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
    const bool horizontal = axis_ == axis::horizontal;
    std::vector<entry> entries;

    for (auto& child : children())
    {
        if (!child || !child->visible)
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
        value.main_size = value.main_preferred;
        entries.push_back(std::move(value));
    }

    unit implicit_main{};
    unit implicit_cross{};
    unit uniform_preferred_sum{};
    unit uniform_maximum = unbounded;
    unit minimum_main{};
    unit minimum_cross{};
    unit uniform_minimum{};
    for (const auto& value : entries)
    {
        const unit margins = value.main_before + value.main_after;
        uniform_preferred_sum += value.main_preferred + margins;
        uniform_minimum =
            std::max(uniform_minimum,
                     (value.fill_main ? value.main_min : value.main_preferred) +
                         margins);
        uniform_maximum =
            std::min(uniform_maximum,
                     (value.fill_main ? std::max(value.main_min, value.main_max)
                                      : value.main_preferred) +
                         margins);
        minimum_main +=
            value.main_before + value.main_after +
            (value.fill_main ? value.main_min : value.main_preferred);
        minimum_cross = std::max(
            minimum_cross,
            value.cross_before + value.cross_after +
                (value.fill_cross ? value.cross_min : value.cross_preferred));
        implicit_main +=
            value.main_before + value.main_preferred + value.main_after;
        implicit_cross = std::max(implicit_cross, value.cross_before +
                                                      value.cross_preferred +
                                                      value.cross_after);
    }
    if (entries.size() > 1)
    {
        implicit_main += *spacing * static_cast<unit>(entries.size() - 1);
        minimum_main += *spacing * static_cast<unit>(entries.size() - 1);
    }
    if (*uniform_cell_sizes && !entries.empty())
    {
        uniform_maximum = std::max(uniform_minimum, uniform_maximum);
        const unit count = static_cast<unit>(entries.size());
        const unit preferred = bounded(uniform_preferred_sum / count,
                                       uniform_minimum, uniform_maximum);
        implicit_main = preferred * count + *spacing * (count - 1);
        minimum_main = uniform_minimum * count + *spacing * (count - 1);
    }

    unit maximum_main = entries.empty() ? unbounded : implicit_main;
    if (*uniform_cell_sizes && !entries.empty())
    {
        maximum_main =
            uniform_maximum >= unbounded
                ? unbounded
                : uniform_maximum * static_cast<unit>(entries.size()) +
                      *spacing * static_cast<unit>(entries.size() - 1);
    }
    unit maximum_cross = entries.empty() ? unbounded : unit{0};
    for (const auto& value : entries)
    {
        if (value.fill_main && !*uniform_cell_sizes)
        {
            maximum_main =
                value.main_max >= unbounded
                    ? unbounded
                    : std::min(unbounded, maximum_main + value.main_max -
                                              value.main_preferred);
        }
        maximum_cross = std::max(
            maximum_cross,
            value.cross_before + value.cross_after +
                (value.fill_cross ? value.cross_max : value.cross_preferred));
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

    const unit available_main = horizontal ? *width : *height;
    const unit available_cross = horizontal ? *height : *width;

    unit uniform_cell{};
    if (*uniform_cell_sizes && !entries.empty())
    {
        const unit count = static_cast<unit>(entries.size());
        uniform_cell = std::max(
            uniform_minimum, (available_main - *spacing * (count - 1)) / count);
        for (auto& value : entries)
        {
            const unit extent = std::max(
                unit{0}, uniform_cell - value.main_before - value.main_after);
            const unit maximum = value.fill_main
                                     ? std::max(value.main_min, value.main_max)
                                     : value.main_preferred;
            value.main_size = std::min(extent, maximum);
        }
    }
    else
    {
        std::vector<axis_cell> cells;
        cells.reserve(entries.size());
        for (const auto& value : entries)
        {
            const auto margins = value.main_before + value.main_after;
            cells.push_back(
                {(value.fill_main ? value.main_min : value.main_preferred) +
                     margins,
                 value.main_preferred + margins,
                 (value.fill_main ? std::max(value.main_min, value.main_max)
                                  : value.main_preferred) +
                     margins,
                 0, value.stretch == 0 ? -1 : value.stretch});
        }
        const auto gaps =
            entries.empty() ? unit{0} : *spacing * (entries.size() - 1);
        allocate_cells(cells, available_main - gaps);
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            auto& value = entries[i];
            value.cell_size = static_cast<unit>(cells[i].extent);
            value.main_size =
                value.fill_main ? bounded(value.cell_size - value.main_before -
                                              value.main_after,
                                          value.main_min, value.main_max)
                                : value.main_preferred;
        }
    }

    auto place_cross = [&](entry& value, unit size) {
        const unit extent = std::max(
            unit{0}, available_cross - value.cross_before - value.cross_after);
        const unit child_size =
            value.fill_cross ? bounded(extent, value.cross_min, value.cross_max)
                             : value.cross_preferred;
        unit position = value.cross_before;
        if (horizontal)
        {
            if (has_alignment(value.alignment, align_bottom))
            {
                position = available_cross - value.cross_after - child_size;
            }
            else if (!has_alignment(value.alignment, align_top))
            {
                position = value.cross_before + (extent - child_size) / unit{2};
            }
            value.child->y = position;
            value.child->height = child_size;
            value.child->width = size;
        }
        else
        {
            const bool should_align_right =
                has_alignment(value.alignment, align_right) ||
                (!has_alignment(value.alignment, align_left) &&
                 !has_alignment(value.alignment, align_hcenter) &&
                 *layout_direction == right_to_left);
            if (should_align_right)
            {
                position = available_cross - value.cross_after - child_size;
            }
            else if (has_alignment(value.alignment, align_hcenter))
            {
                position = value.cross_before + (extent - child_size) / unit{2};
            }
            value.child->x = position;
            value.child->width = child_size;
            value.child->height = size;
        }
    };

    if (*uniform_cell_sizes && !entries.empty())
    {
        unit cursor{};
        for (auto& value : entries)
        {
            value.child->anchors.clear();
            const unit outer =
                value.main_before + value.main_size + value.main_after;
            unit position = cursor;
            const bool at_end = has_alignment(
                value.alignment, horizontal ? align_right : align_bottom);
            const bool centered =
                horizontal ? has_alignment(value.alignment, align_hcenter)
                           : !has_alignment(value.alignment, align_top);
            if (at_end)
            {
                position += uniform_cell - outer;
            }
            else if (centered)
            {
                position += (uniform_cell - outer) / unit{2};
            }
            if (horizontal && *layout_direction == right_to_left)
            {
                position = available_main - position - outer;
            }
            if (horizontal)
            {
                value.child->x = position + value.main_before;
            }
            else
            {
                value.child->y = position + value.main_before;
            }
            place_cross(value, value.main_size);
            cursor += uniform_cell + *spacing;
        }
    }
    else
    {
        unit cursor{};
        for (auto& value : entries)
        {
            value.child->anchors.clear();
            const unit slack = value.cell_size - value.main_before -
                               value.main_after - value.main_size;
            unit position = cursor + value.main_before;
            if (has_alignment(value.alignment,
                              horizontal ? align_right : align_bottom))
            {
                position += slack;
            }
            else if (horizontal ? has_alignment(value.alignment, align_hcenter)
                                : !has_alignment(value.alignment, align_top))
            {
                position += slack / 2;
            }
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
            cursor += value.cell_size + *spacing;
        }
    }
}

} // namespace circle
