#include <circle/grid_layout.hpp>

#include "private/layout_allocation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace circle {
namespace {
constexpr unit unbounded = std::numeric_limits<unit>::max() / 4;
constexpr int maximum_tracks = 4096;

struct track
{
    unit minimum{}, preferred{}, maximum{unbounded}, size{}, position{};
    int stretch{-1};
    bool fill{}, maximum_measured{}, has_item_start{};
};
struct cell
{
    item_ptr child;
    int row{}, column{}, rows{1}, columns{1};
};

struct span_requirement
{
    int start{}, count{}, order{};
    unit minimum{}, preferred{}, maximum{};
    int stretch{};
};

int compact_axis(std::vector<cell>& cells, int count, bool vertical)
{
    std::vector<std::vector<std::size_t>> coverage(count);
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        const auto& value = cells[i];
        const int start = vertical ? value.row : value.column;
        const int span = vertical ? value.rows : value.columns;
        for (int index = start; index < start + span; ++index)
        {
            coverage[index].push_back(i);
        }
    }
    std::vector<int> prefix(count + 1);
    for (int index = 0; index < count; ++index)
    {
        const bool active =
            !coverage[index].empty() &&
            (index == 0 || coverage[index] != coverage[index - 1]);
        prefix[index + 1] = prefix[index] + (active ? 1 : 0);
    }
    for (auto& value : cells)
    {
        auto& start = vertical ? value.row : value.column;
        auto& span = vertical ? value.rows : value.columns;
        span = prefix[start + span] - prefix[start];
        start = prefix[start];
    }
    return prefix.back();
}

void normalize_uniform_tracks(std::vector<track>& tracks)
{
    if (tracks.empty())
    {
        return;
    }
    unit minimum{};
    unit maximum = unbounded;
    unit preferred{};
    for (const auto& value : tracks)
    {
        minimum = std::max(minimum, value.minimum);
        maximum =
            std::min(maximum, value.fill ? value.maximum : value.preferred);
        preferred += value.preferred;
    }
    maximum = std::max(minimum, maximum);
    preferred = std::clamp(preferred / static_cast<unit>(tracks.size()),
                           minimum, maximum);
    for (auto& value : tracks)
    {
        value.minimum = minimum;
        value.preferred = preferred;
        value.maximum = maximum;
    }
}

// Qt Quick Layouts: a track grows only when filled, so the grid's own
// maximum is the sum of fill tracks' maxima and other tracks' preferred sizes.
unit derived_maximum(const std::vector<track>& tracks, unit spacing)
{
    if (tracks.empty())
    {
        return -1;
    }
    unit result = spacing * (tracks.size() - 1);
    for (const auto& value : tracks)
    {
        if (value.fill && value.maximum >= unbounded)
        {
            return -1;
        }
        result += value.fill ? value.maximum : value.preferred;
    }
    return result;
}

unit derived_minimum(const std::vector<track>& tracks, unit spacing)
{
    unit result = tracks.empty() ? 0 : spacing * (tracks.size() - 1);
    for (const auto& value : tracks)
    {
        result += value.minimum;
    }
    return result;
}

unit sum(const std::vector<track>& tracks, bool preferred, unit spacing)
{
    unit result = tracks.empty() ? 0 : spacing * (tracks.size() - 1);
    for (const auto& value : tracks)
    {
        result += preferred ? value.preferred : value.size;
    }
    return result;
}

void measure(std::vector<track>& tracks, std::vector<span_requirement>& spans,
             int start, int span, unit minimum, unit preferred, unit maximum,
             bool fill, int stretch, int order)
{
    minimum = std::max(0.f, minimum);
    maximum = maximum < 0 ? unbounded : std::max(minimum, maximum);
    preferred = std::clamp(preferred, minimum, maximum);
    if (!fill)
    {
        minimum = maximum = preferred;
    }
    minimum = detail::ceil_to_pixel(minimum);
    maximum = std::max(minimum, maximum);
    preferred = std::clamp(preferred, minimum, maximum);
    tracks[start].has_item_start = true;
    for (int index = start; index < start + span; ++index)
    {
        tracks[index].fill |= fill;
    }
    if (span > 1)
    {
        spans.push_back(
            {start, span, order, minimum, preferred, maximum, stretch});
        return;
    }
    auto& value = tracks[start];
    value.minimum = std::max(value.minimum, minimum);
    if (stretch > 0)
    {
        value.stretch = std::max(value.stretch, stretch);
    }
    value.maximum =
        value.maximum_measured ? std::max(value.maximum, maximum) : maximum;
    value.maximum_measured = true;
    value.maximum = std::max(value.minimum, value.maximum);
    value.preferred = std::clamp(std::max(value.preferred, preferred),
                                 value.minimum, value.maximum);
}

std::vector<unit> span_sizes(std::vector<detail::layout_axis_cell> cells,
                             unit requested, unit spacing,
                             bool equal_default_growth)
{
    const auto gaps = spacing * (cells.size() - 1);
    detail::allocate_layout_axis(cells, requested - gaps, equal_default_growth);
    double total = gaps;
    for (const auto& value : cells)
    {
        total += value.extent;
    }
    std::vector<unit> result;
    double cursor = 0;
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        const auto position = std::round(cursor);
        cursor += cells[i].extent + spacing;
        const auto end =
            i + 1 < cells.size() ? std::round(cursor) - spacing : total;
        result.push_back(static_cast<unit>(
            std::max(cells[i].minimum, std::round(end - position))));
    }
    return result;
}

void measure_spans(std::vector<track>& tracks,
                   std::vector<span_requirement>& spans, unit spacing)
{
    std::stable_sort(spans.begin(), spans.end(),
                     [](const auto& a, const auto& b) {
                         if (a.start != b.start)
                         {
                             return a.start < b.start;
                         }
                         if (a.count != b.count)
                         {
                             return a.count < b.count;
                         }
                         return a.order < b.order;
                     });
    // Qt uses equal default growth when a track has no item starting there.
    const bool equal_default_growth =
        std::any_of(tracks.begin(), tracks.end(),
                    [](const auto& value) { return !value.has_item_start; });
    for (std::size_t index = 0; index < spans.size();)
    {
        auto requirement = spans[index++];
        while (index < spans.size() &&
               spans[index].start == requirement.start &&
               spans[index].count == requirement.count)
        {
            const auto& next = spans[index++];
            requirement.minimum = std::max(requirement.minimum, next.minimum);
            requirement.preferred =
                std::max(requirement.preferred, next.preferred);
            requirement.maximum = std::max(requirement.maximum, next.maximum);
            requirement.stretch = next.stretch;
        }
        requirement.preferred = std::clamp(
            requirement.preferred, requirement.minimum, requirement.maximum);
        std::vector<detail::layout_axis_cell> cells;
        unit minimum = spacing * (requirement.count - 1);
        unit preferred = minimum, maximum = minimum;
        for (int offset = 0; offset < requirement.count; ++offset)
        {
            const auto& value = tracks[requirement.start + offset];
            cells.push_back({value.minimum, value.preferred, value.maximum, 0,
                             value.stretch});
            minimum += value.minimum;
            preferred += value.preferred;
            maximum = std::min(unbounded, maximum + value.maximum);
        }
        std::vector<unit> minimum_sizes, preferred_sizes, maximum_sizes;
        if (requirement.minimum > minimum)
        {
            minimum_sizes = span_sizes(cells, requirement.minimum, spacing,
                                       equal_default_growth);
        }
        if (requirement.preferred > preferred)
        {
            preferred_sizes = span_sizes(cells, requirement.preferred, spacing,
                                         equal_default_growth);
        }
        if (requirement.maximum < maximum)
        {
            maximum_sizes = span_sizes(cells, requirement.maximum, spacing,
                                       equal_default_growth);
        }
        for (int offset = 0; offset < requirement.count; ++offset)
        {
            auto& value = tracks[requirement.start + offset];
            if (!minimum_sizes.empty())
            {
                value.minimum = std::max(value.minimum, minimum_sizes[offset]);
            }
            if (!maximum_sizes.empty())
            {
                value.maximum =
                    value.maximum_measured
                        ? std::max(value.maximum, maximum_sizes[offset])
                        : maximum_sizes[offset];
                value.maximum_measured = true;
            }
            value.maximum = std::max(value.minimum, value.maximum);
            const auto wanted =
                preferred_sizes.empty()
                    ? value.preferred
                    : std::max(value.preferred, preferred_sizes[offset]);
            value.preferred = std::clamp(wanted, value.minimum, value.maximum);
            if (requirement.stretch > 0)
            {
                value.stretch = std::max(value.stretch, requirement.stretch);
            }
        }
    }
}

void distribute(std::vector<track>& tracks, unit available, unit spacing,
                bool uniform)
{
    std::vector<detail::layout_axis_cell> cells;
    cells.reserve(tracks.size());
    const auto gaps = tracks.empty() ? unit{0} : spacing * (tracks.size() - 1);
    if (uniform && !tracks.empty())
    {
        const unit common = std::max(tracks.front().minimum,
                                     (available - gaps) / tracks.size());
        for (const auto& value : tracks)
        {
            cells.push_back({value.minimum, common, common, common, 0});
        }
    }
    else
    {
        for (const auto& value : tracks)
        {
            cells.push_back({value.minimum, value.preferred,
                             value.fill ? value.maximum : value.preferred, 0,
                             value.stretch});
        }
        detail::allocate_layout_axis(
            cells, available - gaps,
            std::any_of(tracks.begin(), tracks.end(), [](const auto& value) {
                return !value.has_item_start;
            }));
    }
    const auto positions = detail::snap_layout_axis(cells, spacing, available);
    for (std::size_t i = 0; i < tracks.size(); ++i)
    {
        tracks[i].size = static_cast<unit>(cells[i].extent);
        tracks[i].position = static_cast<unit>(positions[i]);
    }
}

void place_axis(property<unit>& position, property<unit>& size, unit start,
                unit extent, unit implicit, unit minimum, unit preferred,
                unit maximum, unit before, unit after, bool fill, bool end,
                bool center)
{
    const auto lower = std::max(0.f, minimum);
    const auto upper = maximum < 0 ? unbounded : std::max(lower, maximum);
    const auto available = std::max(0.f, extent - before - after);
    const auto natural = preferred < 0
                             ? std::max(0.f, detail::ceil_to_pixel(implicit))
                             : preferred;
    const auto value = std::clamp(fill ? available : natural, lower, upper);
    position = start +
               static_cast<unit>(
                   detail::snap_to_pixel(end      ? available - value
                                         : center ? (available - value) / 2
                                                  : 0)) +
               before;
    size = value;
}
} // namespace

namespace {
bool on_baseline(const cell& value)
{
    return value.rows == 1 &&
           detail::aligns_baseline(*value.child->layout().alignment);
}

unit baseline_item_height(const layout_attached& hints, unit implicit_height,
                          unit minimum, unit maximum)
{
    minimum = std::max(unit{0}, minimum);
    if (*hints.fill_height)
    {
        return minimum;
    }
    const unit preferred = *hints.preferred_height < 0
                               ? detail::ceil_to_pixel(implicit_height)
                               : *hints.preferred_height;
    return std::clamp(preferred, minimum,
                      maximum < 0 ? unbounded : std::max(minimum, maximum));
}
} // namespace

grid_layout::grid_layout()
{
    layout().fill_width = layout().fill_height = true;
    auto changed = [this] { schedule(); };
    children_changed += changed;
    child_geometry_changed += changed;
    child_visibility_changed += changed;
    width.value_changed() += changed;
    height.value_changed() += changed;
    columns.value_changed() += changed;
    rows.value_changed() += changed;
    column_spacing.value_changed() += changed;
    row_spacing.value_changed() += changed;
    flow.value_changed() += changed;
    layout_direction.value_changed() += changed;
    uniform_cell_widths.value_changed() += changed;
    uniform_cell_heights.value_changed() += changed;
    schedule();
}

void grid_layout::schedule()
{
    // Requests made while arranging come from children re-measuring to the
    // size we just gave them; they need another pass.
    if (arranging_)
    {
        hints_changed_while_arranging_ = true;
    }
    else
    {
        set_polish_needed();
    }
}

void grid_layout::polish()
{
    observed_.erase(std::remove_if(observed_.begin(), observed_.end(),
                                   [this](const auto& value) {
                                       return !value.child ||
                                              value.child->parent() != this;
                                   }),
                    observed_.end());
    std::vector<cell> cells;
    for (const auto& child : children())
    {
        if (!child)
        {
            continue;
        }
        if (std::ranges::find(observed_, child, &observation::child) ==
            observed_.end())
        {
            observed_.push_back({child, {}});
            auto self = item::tracking_from(this);
            const auto changed = [self, child]() mutable {
                if (self && child && child->parent() == self)
                {
                    self->schedule();
                }
            };
            auto& connections = observed_.back().connections;
            connections.emplace_back(
                child->layout().changed().connect(changed));
            connections.emplace_back(
                child->implicit_width.value_changed().connect(changed));
            connections.emplace_back(
                child->implicit_height.value_changed().connect(changed));
            connections.emplace_back(
                child->baseline_offset.value_changed().connect(changed));
        }
        if (detail::explicitly_visible(*child))
        {
            const auto& hints = child->layout();
            cells.push_back(
                {child, *hints.row, *hints.column,
                 std::clamp(*hints.row_span, 1, maximum_tracks),
                 std::clamp(*hints.column_span, 1, maximum_tracks)});
        }
    }
    std::set<std::pair<int, int>> occupied;
    const auto occupy = [&](const cell& cell) {
        for (int row = cell.row; row < cell.row + cell.rows; ++row)
        {
            for (int column = cell.column; column < cell.column + cell.columns;
                 ++column)
            {
                occupied.emplace(row, column);
            }
        }
    };
    const auto fits = [&](int row, int column, const cell& cell) {
        if (row < 0 || column < 0 || row + cell.rows > maximum_tracks ||
            column + cell.columns > maximum_tracks)
        {
            return false;
        }
        for (int r = row; r < row + cell.rows; ++r)
        {
            for (int c = column; c < column + cell.columns; ++c)
            {
                if (occupied.count({r, c}))
                {
                    return false;
                }
            }
        }
        return true;
    };
    const bool horizontal = flow == left_to_right;
    int automatic_limit = 0;
    int largest_span = 1;
    for (const auto& cell : cells)
    {
        const int span = horizontal ? cell.columns : cell.rows;
        automatic_limit = std::min(maximum_tracks, automatic_limit + span);
        largest_span = std::max(largest_span, span);
    }
    const int limit =
        std::clamp(horizontal ? (*columns > 0 ? *columns : automatic_limit)
                              : (*rows > 0 ? *rows : automatic_limit),
                   largest_span, maximum_tracks);
    // As in Qt Quick, cells are placed in child order from a position that
    // only moves forward: an explicit cell moves it (an unset component of an
    // explicit cell is 0, an out-of-range one is ignored) and automatic cells
    // search onwards from it, so holes left behind are not filled.
    int next_row = 0, next_column = 0;
    int& flow_index = horizontal ? next_column : next_row;
    int& cross_index = horizontal ? next_row : next_column;
    int row_count = 0, column_count = 0;
    for (auto& cell : cells)
    {
        int row = -1, column = -1;
        if (cell.row >= 0 || cell.column >= 0)
        {
            row = std::max(cell.row, 0);
            column = std::max(cell.column, 0);
            if (*rows > 0 && row >= *rows)
            {
                row = -1;
            }
            if (*columns > 0 && column >= *columns)
            {
                column = -1;
            }
        }
        if (row >= 0)
        {
            next_row = row;
        }
        if (column >= 0)
        {
            next_column = column;
        }
        if (row < 0 || column < 0)
        {
            const int span = horizontal ? cell.columns : cell.rows;
            while (cross_index < maximum_tracks &&
                   (flow_index + span > limit ||
                    !fits(next_row, next_column, cell)))
            {
                if (++flow_index >= limit)
                {
                    flow_index = 0;
                    ++cross_index;
                }
            }
            if (cross_index >= maximum_tracks)
            {
                cell.row = cell.column = -1;
                continue;
            }
        }
        cell.row = next_row;
        cell.column = next_column;
        if (fits(cell.row, cell.column, cell))
        {
            occupy(cell);
        }
        if (cell.row + cell.rows > maximum_tracks ||
            cell.column + cell.columns > maximum_tracks)
        {
            continue;
        }
        row_count = std::max(row_count, cell.row + cell.rows);
        column_count = std::max(column_count, cell.column + cell.columns);
    }
    const auto valid = [&](const cell& cell) {
        return cell.row >= 0 && cell.column >= 0 &&
               cell.row + cell.rows <= row_count &&
               cell.column + cell.columns <= column_count;
    };
    cells.erase(
        std::remove_if(cells.begin(), cells.end(),
                       [&](const auto& value) { return !valid(value); }),
        cells.end());
    column_count = compact_axis(cells, column_count, false);
    row_count = compact_axis(cells, row_count, true);
    std::vector<track> horizontal_tracks(column_count),
        vertical_tracks(row_count);
    std::vector<span_requirement> horizontal_spans, vertical_spans;
    const unit hspacing = std::max(0.f, *column_spacing),
               vspacing = std::max(0.f, *row_spacing);
    for (const auto& cell : cells)
    {
        if (!valid(cell))
        {
            continue;
        }
        const auto& hints = cell.child->layout();
        const auto hm =
            hints.effective_left_margin() + hints.effective_right_margin();
        const auto vm =
            hints.effective_top_margin() + hints.effective_bottom_margin();
        measure(horizontal_tracks, horizontal_spans, cell.column, cell.columns,
                std::max(0.f, hints.effective_minimum_width()) + hm,
                (*hints.preferred_width < 0
                     ? detail::ceil_to_pixel(*cell.child->implicit_width)
                     : *hints.preferred_width) +
                    hm,
                hints.effective_maximum_width() < 0
                    ? -1.f
                    : hints.effective_maximum_width() + hm,
                *hints.fill_width, *hints.horizontal_stretch_factor, cell.row);
        measure(vertical_tracks, vertical_spans, cell.row, cell.rows,
                std::max(0.f, hints.effective_minimum_height()) + vm,
                (*hints.preferred_height < 0
                     ? detail::ceil_to_pixel(*cell.child->implicit_height)
                     : *hints.preferred_height) +
                    vm,
                hints.effective_maximum_height() < 0
                    ? -1.f
                    : hints.effective_maximum_height() + vm,
                *hints.fill_height, *hints.vertical_stretch_factor,
                cell.column);
    }
    // As in Qt Quick Layouts, items on the baseline make their row as high as
    // the part above it and the part below it need together.
    std::vector<detail::baseline_extent> baselines(row_count);
    for (const auto& cell : cells)
    {
        if (on_baseline(cell))
        {
            const auto& hints = cell.child->layout();
            const unit height = detail::ceil_to_pixel(
                baseline_item_height(hints, *cell.child->implicit_height,
                                     hints.effective_minimum_height(),
                                     hints.effective_maximum_height()) +
                hints.effective_top_margin() + hints.effective_bottom_margin());
            baselines[cell.row].add(*cell.child->baseline_offset, height);
        }
    }
    for (int row = 0; row < row_count; ++row)
    {
        auto& track = vertical_tracks[row];
        track.minimum = std::max(track.minimum, baselines[row].size());
        track.maximum = std::max(track.minimum, track.maximum);
        track.preferred = std::max(track.minimum, track.preferred);
    }
    measure_spans(horizontal_tracks, horizontal_spans, hspacing);
    measure_spans(vertical_tracks, vertical_spans, vspacing);
    if (uniform_cell_widths)
    {
        normalize_uniform_tracks(horizontal_tracks);
    }
    if (uniform_cell_heights)
    {
        normalize_uniform_tracks(vertical_tracks);
    }
    layout().set_derived_minimum(derived_minimum(horizontal_tracks, hspacing),
                                 derived_minimum(vertical_tracks, vspacing));
    layout().set_derived_maximum(derived_maximum(horizontal_tracks, hspacing),
                                 derived_maximum(vertical_tracks, vspacing));
    const unit natural_width = sum(horizontal_tracks, true, hspacing);
    const unit natural_height = sum(vertical_tracks, true, vspacing);
    // Qt Quick Layouts rearrange only at a valid (non-negative) size; the
    // children keep their geometry otherwise.
    if (*width < 0 || *height < 0)
    {
        implicit_width = natural_width;
        implicit_height = natural_height;
        return;
    }
    arranging_ = true;
    distribute(horizontal_tracks, *width, hspacing, *uniform_cell_widths);
    distribute(vertical_tracks, *height, vspacing, *uniform_cell_heights);
    for (auto& cell : cells)
    {
        if (!valid(cell))
        {
            continue;
        }
        const auto& first_column = horizontal_tracks[cell.column];
        const auto& last_column =
            horizontal_tracks[cell.column + cell.columns - 1];
        const auto& first_row = vertical_tracks[cell.row];
        const auto& last_row = vertical_tracks[cell.row + cell.rows - 1];
        const unit x = first_column.position;
        const unit y = first_row.position;
        const unit w = last_column.position + last_column.size - x;
        const unit h = last_row.position + last_row.size - y;
        const bool rtl = layout_direction == linear_layout::right_to_left;
        const auto& hints = cell.child->layout();
        const auto alignment = *hints.alignment;
        cell.child->anchors.clear();
        place_axis(cell.child->x, cell.child->width, x, w,
                   *cell.child->implicit_width, hints.effective_minimum_width(),
                   *hints.preferred_width, hints.effective_maximum_width(),
                   hints.effective_left_margin(),
                   hints.effective_right_margin(), *hints.fill_width,
                   alignment & align_right, alignment & align_hcenter);
        if (rtl)
        {
            const auto left = hints.effective_left_margin();
            const auto outer_width =
                left + *cell.child->width + hints.effective_right_margin();
            cell.child->x =
                *width - (*cell.child->x - left) - outer_width + left;
        }
        if (on_baseline(cell))
        {
            cell.child->y = y + baselines[cell.row].position_within(h) -
                            *cell.child->baseline_offset +
                            hints.effective_top_margin();
            cell.child->height =
                baseline_item_height(hints, *cell.child->implicit_height,
                                     hints.effective_minimum_height(),
                                     hints.effective_maximum_height());
            continue;
        }
        place_axis(
            cell.child->y, cell.child->height, y, h,
            *cell.child->implicit_height, hints.effective_minimum_height(),
            *hints.preferred_height, hints.effective_maximum_height(),
            hints.effective_top_margin(), hints.effective_bottom_margin(),
            *hints.fill_height, alignment & align_bottom,
            !(alignment & (align_top | align_bottom)));
    }
    arranging_ = false;
    if (std::exchange(hints_changed_while_arranging_, false))
    {
        set_polish_needed();
    }
    implicit_width = natural_width;
    implicit_height = natural_height;
}
} // namespace circle
