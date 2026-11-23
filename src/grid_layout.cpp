#include <circle/grid_layout.hpp>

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
    unit minimum{}, preferred{}, maximum{unbounded}, size{}, stretch{};
    bool fill{};
};
struct cell
{
    item_ptr child;
    int row{}, column{}, rows{1}, columns{1};
};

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

void measure(std::vector<track>& tracks, int start, int span, unit minimum,
             unit preferred, unit maximum, bool fill, int stretch, unit spacing)
{
    minimum = std::max(0.f, minimum);
    maximum = maximum < 0 ? unbounded : std::max(minimum, maximum);
    preferred = std::clamp(preferred, minimum, maximum);
    if (!fill)
    {
        minimum = preferred;
    }
    unit total_min = spacing * (span - 1);
    unit total_preferred = total_min;
    for (int i = start; i < start + span; ++i)
    {
        total_min += tracks[i].minimum;
        total_preferred += tracks[i].preferred;
    }
    for (int i = start; i < start + span; ++i)
    {
        auto& value = tracks[i];
        value.minimum += std::max(0.f, minimum - total_min) / span;
        value.preferred += std::max(0.f, preferred - total_preferred) / span;
        value.preferred = std::max(value.minimum, value.preferred);
        value.fill |= fill;
        value.stretch = std::max(
            value.stretch, stretch >= 0 ? static_cast<unit>(stretch) / span
                                        : preferred / span);
        if (span == 1 && fill)
        {
            value.maximum = std::min(value.maximum, maximum);
        }
        value.maximum = std::max(value.minimum, value.maximum);
    }
}

void distribute(std::vector<track>& tracks, unit available, unit spacing,
                bool uniform)
{
    unit largest{};
    for (auto& value : tracks)
    {
        largest = std::max(largest, value.preferred);
    }
    for (auto& value : tracks)
    {
        value.size = std::clamp(uniform ? largest : value.preferred,
                                value.minimum, value.maximum);
    }
    if (uniform && !tracks.empty())
    {
        const unit common = std::max(
            tracks.front().minimum,
            (available - spacing * (tracks.size() - 1)) / tracks.size());
        for (auto& value : tracks)
        {
            value.size = common;
        }
        return;
    }
    for (std::size_t pass = 0; pass <= tracks.size(); ++pass)
    {
        const auto delta = available - sum(tracks, false, spacing);
        if (std::abs(delta) < .001f)
        {
            return;
        }
        unit weights{};
        for (const auto& value : tracks)
        {
            if (value.fill && (delta > 0 ? value.size < value.maximum
                                         : value.size > value.minimum))
            {
                weights += std::max(1.f, value.stretch);
            }
        }
        if (!weights)
        {
            return;
        }
        for (auto& value : tracks)
        {
            if (value.fill)
            {
                value.size = std::clamp(
                    value.size + delta * std::max(1.f, value.stretch) / weights,
                    value.minimum, value.maximum);
            }
        }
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
    const auto natural = preferred < 0 ? std::max(0.f, implicit) : preferred;
    const auto value = std::clamp(fill ? available : natural, lower, upper);
    position = start + before +
               (end      ? available - value
                : center ? (available - value) / 2
                         : 0);
    size = value;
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
                                              value.child->parent != this;
                                   }),
                    observed_.end());
    std::vector<cell> cells;
    for (auto child : children())
    {
        if (!child)
        {
            continue;
        }
        if (std::find_if(observed_.begin(), observed_.end(),
                         [child](const auto& value) {
                             return value.child == child;
                         }) == observed_.end())
        {
            observed_.push_back({child, {}});
            auto self = item::tracking_from(this);
            const auto changed = [self, child]() mutable {
                if (self && child && child->parent == self)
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
        }
        if (child->visible)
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
    for (auto& cell : cells)
    {
        if (cell.row >= 0 && cell.column >= 0 &&
            fits(cell.row, cell.column, cell))
        {
            occupy(cell);
        }
    }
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
    int row_count = 0, column_count = 0;
    for (auto& cell : cells)
    {
        if (cell.row < 0 || cell.column < 0)
        {
            bool found = false;
            for (int index = 0; index < maximum_tracks * limit && !found;
                 ++index)
            {
                const int row = cell.row >= 0 ? cell.row
                                : horizontal  ? index / limit
                                              : index % limit;
                const int column = cell.column >= 0 ? cell.column
                                   : horizontal     ? index % limit
                                                    : index / limit;
                if ((horizontal && cell.column < 0 &&
                     column + cell.columns > limit) ||
                    (!horizontal && cell.row < 0 && row + cell.rows > limit))
                {
                    continue;
                }
                if (fits(row, column, cell))
                {
                    cell.row = row;
                    cell.column = column;
                    occupy(cell);
                    found = true;
                }
            }
            if (!found)
            {
                continue;
            }
        }
        if (cell.row + cell.rows > maximum_tracks ||
            cell.column + cell.columns > maximum_tracks)
        {
            continue;
        }
        row_count = std::max(row_count, cell.row + cell.rows);
        column_count = std::max(column_count, cell.column + cell.columns);
    }
    std::vector<track> horizontal_tracks(column_count),
        vertical_tracks(row_count);
    const auto valid = [&](const cell& cell) {
        return cell.row >= 0 && cell.column >= 0 &&
               cell.row + cell.rows <= row_count &&
               cell.column + cell.columns <= column_count;
    };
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
        measure(horizontal_tracks, cell.column, cell.columns,
                std::max(0.f, hints.effective_minimum_width()) + hm,
                (*hints.preferred_width < 0 ? *cell.child->implicit_width
                                            : *hints.preferred_width) +
                    hm,
                hints.effective_maximum_width() < 0
                    ? -1.f
                    : hints.effective_maximum_width() + hm,
                *hints.fill_width, *hints.horizontal_stretch_factor, hspacing);
        measure(vertical_tracks, cell.row, cell.rows,
                std::max(0.f, hints.effective_minimum_height()) + vm,
                (*hints.preferred_height < 0 ? *cell.child->implicit_height
                                             : *hints.preferred_height) +
                    vm,
                hints.effective_maximum_height() < 0
                    ? -1.f
                    : hints.effective_maximum_height() + vm,
                *hints.fill_height, *hints.vertical_stretch_factor, vspacing);
    }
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
    arranging_ = true;
    distribute(horizontal_tracks, *width, hspacing, *uniform_cell_widths);
    distribute(vertical_tracks, *height, vspacing, *uniform_cell_heights);
    for (auto& cell : cells)
    {
        if (!valid(cell))
        {
            continue;
        }
        unit x{}, y{}, w{}, h{};
        for (int i = 0; i < cell.column; ++i)
        {
            x += horizontal_tracks[i].size + hspacing;
        }
        for (int i = 0; i < cell.row; ++i)
        {
            y += vertical_tracks[i].size + vspacing;
        }
        for (int i = cell.column; i < cell.column + cell.columns; ++i)
        {
            w += horizontal_tracks[i].size;
        }
        for (int i = cell.row; i < cell.row + cell.rows; ++i)
        {
            h += vertical_tracks[i].size;
        }
        w += hspacing * (cell.columns - 1);
        h += vspacing * (cell.rows - 1);
        const bool rtl = layout_direction == linear_layout::right_to_left;
        if (rtl)
        {
            x = *width - x - w;
        }
        const auto& hints = cell.child->layout();
        const auto alignment = *hints.alignment;
        cell.child->anchors.clear();
        place_axis(cell.child->x, cell.child->width, x, w,
                   *cell.child->implicit_width, hints.effective_minimum_width(),
                   *hints.preferred_width, hints.effective_maximum_width(),
                   hints.effective_left_margin(),
                   hints.effective_right_margin(), *hints.fill_width,
                   (alignment & align_right) ||
                       (rtl && !(alignment & (align_left | align_hcenter))),
                   alignment & align_hcenter);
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
