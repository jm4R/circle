#include <circle/grid.hpp>

#include <algorithm>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

namespace circle {

grid::grid()
{
    row_spacing = BIND_EQ(spacing);
    column_spacing = BIND_EQ(spacing);

    auto schedule = [this] { set_polish_needed(); };
    rows.value_changed().connect(schedule);
    columns.value_changed().connect(schedule);
    row_spacing.value_changed().connect(schedule);
    column_spacing.value_changed().connect(schedule);
    flow.value_changed().connect(schedule);
}

void grid::reposition()
{
    std::vector<item_ptr> items;
    items.reserve(children().size());
    for (const auto& child : children())
    {
        if (!child || !child->visible || *child->width <= unit{0} ||
            *child->height <= unit{0})
        {
            continue;
        }
        items.push_back(child);
    }

    const auto maximum_count =
        static_cast<std::size_t>(std::numeric_limits<int>::max());
    const int count = static_cast<int>(std::min(items.size(), maximum_count));
    int column_count = *columns;
    int row_count = *rows;
    if (column_count <= 0 && row_count <= 0)
    {
        column_count = 4;
        row_count = (count + 3) / 4;
    }
    else if (row_count <= 0)
    {
        row_count = (count + column_count - 1) / column_count;
    }
    else if (column_count <= 0)
    {
        column_count = (count + row_count - 1) / row_count;
    }

    if (column_count <= 0 || row_count <= 0)
    {
        set_content_width(*left_padding + *right_padding);
        set_content_height(*top_padding + *bottom_padding);
        return;
    }

    const long long capacity = static_cast<long long>(column_count) *
                               static_cast<long long>(row_count);
    const int layout_count =
        static_cast<int>(std::min<long long>(count, capacity));
    const int used_columns = std::max(1, std::min(column_count, layout_count));
    const int used_rows = std::max(1, std::min(row_count, layout_count));
    std::vector<unit> column_widths(static_cast<std::size_t>(used_columns));
    std::vector<unit> row_heights(static_cast<std::size_t>(used_rows));

    auto cell_for = [&](int index) {
        if (*flow == left_to_right)
        {
            return std::pair{index / column_count, index % column_count};
        }
        return std::pair{index % row_count, index / row_count};
    };

    for (int index = 0; index < layout_count; ++index)
    {
        const auto [row_index, column_index] = cell_for(index);
        column_widths[static_cast<std::size_t>(column_index)] =
            std::max(column_widths[static_cast<std::size_t>(column_index)],
                     *items[static_cast<std::size_t>(index)]->width);
        row_heights[static_cast<std::size_t>(row_index)] =
            std::max(row_heights[static_cast<std::size_t>(row_index)],
                     *items[static_cast<std::size_t>(index)]->height);
    }

    std::vector<unit> column_offsets(column_widths.size(), *left_padding);
    for (std::size_t index = 1; index < column_offsets.size(); ++index)
    {
        column_offsets[index] = column_offsets[index - 1] +
                                column_widths[index - 1] + *column_spacing;
    }

    std::vector<unit> row_offsets(row_heights.size(), *top_padding);
    for (std::size_t index = 1; index < row_offsets.size(); ++index)
    {
        row_offsets[index] =
            row_offsets[index - 1] + row_heights[index - 1] + *row_spacing;
    }

    for (int index = 0; index < layout_count; ++index)
    {
        const auto [row_index, column_index] = cell_for(index);
        auto& child = *items[static_cast<std::size_t>(index)];
        place_horizontally(
            child, column_offsets[static_cast<std::size_t>(column_index)]);
        child.y = row_offsets[static_cast<std::size_t>(row_index)];
    }
    const auto allocated_columns =
        *flow == left_to_right
            ? std::min<long long>(column_count,
                                  static_cast<long long>(layout_count) + 1)
            : column_count;
    const auto allocated_rows =
        *flow == left_to_right
            ? row_count
            : std::min<long long>(row_count,
                                  static_cast<long long>(layout_count) + 1);
    set_content_width(column_offsets.back() + column_widths.back() +
                      *column_spacing *
                          static_cast<float>(allocated_columns - used_columns) +
                      *right_padding);
    set_content_height(row_offsets.back() + row_heights.back() +
                       *row_spacing *
                           static_cast<float>(allocated_rows - used_rows) +
                       *bottom_padding);
}

} // namespace circle
