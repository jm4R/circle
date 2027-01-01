#include <circle/accessibility.hpp>
#include <circle/table_view.hpp>

#include <circle/reactive/bind.hpp>
#include <circle/scene.hpp>

#include "private/row_extents.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>

namespace circle {

namespace {
// Size of cells whose delegates have no implicit size, as in Qt.
constexpr unit default_size = 50;
constexpr unit minimum_dragged_size = 10;
constexpr unit border_reach = 5;
constexpr unit drag_threshold = 10;
} // namespace

table_view_base::table_view_base()
{
    rows_.extents = std::make_unique<detail::row_extents>();
    columns_.extents = std::make_unique<detail::row_extents>();
    content_width = BIND_EQ(total_width_);
    content_height = BIND_EQ(total_height_);

    const auto follow = [this] { refresh(); };
    content_x.value_changed() += follow;
    content_y.value_changed() += follow;
    width.value_changed() += follow;
    height.value_changed() += follow;
    row_spacing.value_changed() += [this](unit value) {
        forget_sizes(rows_);
        rows_.extents->set_spacing(value);
        sizes_changed();
    };
    column_spacing.value_changed() += [this](unit value) {
        forget_sizes(columns_);
        columns_.extents->set_spacing(value);
        sizes_changed();
    };
    const auto resync = [this] { follow_sync_view(); };
    sync_view.value_changed() += resync;
    sync_direction.value_changed() += resync;
    const auto show = [this] {
        if (!moving_current_)
        {
            show_current();
        }
    };
    current_row.value_changed() += show;
    current_column.value_changed() += show;
    const auto restate = [this] {
        request_semantic_update();
        update_cell_states();
    };
    current_row.value_changed() += restate;
    current_column.value_changed() += restate;
    selection_changed += [this] { request_semantic_update(); };
    selection_behavior.value_changed() += [this] {
        request_semantic_update();
        clear_selection();
    };
    selection_mode.value_changed() += [this] { clear_selection(); };
    key_pressed.connect_own([this](key_event& ev) {
        if (*enabled && (editor_ ? handle_editor_key(ev) : handle_edit_key(ev)))
        {
            ev.accepted = true;
            return;
        }
        if (editor_ || !key_navigation_enabled || !*enabled || *rows == 0 ||
            *columns == 0)
        {
            return;
        }
        const auto self = item::tracking_from(this);
        const table_cell before{*current_row, *current_column};
        ev.accepted = navigate(ev.key);
        const table_cell now{*current_row, *current_column};
        if (!self || !ev.accepted || now == before)
        {
            return;
        }
        const bool extends =
            (ev.modifiers & key_modifiers::shift) != key_modifiers::none &&
            before.is_valid() && selection_behavior != selection_disabled &&
            selection_mode != single_selection;
        if (!extends)
        {
            clear_selection();
            return;
        }
        if (!anchor_.is_valid())
        {
            anchor_ = before;
        }
        select(anchor_, now);
    });
}

table_view_base::~table_view_base() = default;

void table_view_base::refresh()
{
    update_cells();
    redraw();
}

// ---- axes

table_view_base* table_view_base::column_owner()
{
    auto* other = sync_view->get();
    return other && (*sync_direction & sync_horizontally)
               ? other->column_owner()
               : this;
}

table_view_base* table_view_base::row_owner()
{
    auto* other = sync_view->get();
    return other && (*sync_direction & sync_vertically) ? other->row_owner()
                                                        : this;
}

const table_view_base::axis& table_view_base::column_axis() const
{
    return const_cast<table_view_base*>(this)->column_owner()->columns_;
}

const table_view_base::axis& table_view_base::row_axis() const
{
    return const_cast<table_view_base*>(this)->row_owner()->rows_;
}

std::optional<unit> table_view_base::requested_size(const axis& from,
                                                    int index) const
{
    if (const auto found = from.explicit_sizes.find(index);
        found != from.explicit_sizes.end())
    {
        return found->second;
    }
    if (from.provider)
    {
        if (const unit size = from.provider(index); size >= 0)
        {
            return size;
        }
    }
    return std::nullopt;
}

void table_view_base::set_size(axis& target, int index, unit size, unit spacing)
{
    // A hidden row or column takes its spacing with it.
    target.extents->measure(index, size > 0 ? size : -spacing);
}

bool table_view_base::needs_size(axis& target, int index, unit spacing)
{
    if (index >= target.extents->count() || target.extents->is_measured(index))
    {
        return false;
    }
    if (const auto size = requested_size(target, index))
    {
        set_size(target, index, *size, spacing);
        return false;
    }
    return true;
}

bool table_view_base::needs_column_width(int column)
{
    return column_owner() == this &&
           needs_size(columns_, column, *column_spacing);
}

bool table_view_base::needs_row_height(int row)
{
    return row_owner() == this && needs_size(rows_, row, *row_spacing);
}

void table_view_base::measure_column(int column, unit width)
{
    columns_.extents->measure(column, width > 0 ? width : default_size);
}

bool table_view_base::widens_column(int column) const
{
    return const_cast<table_view_base*>(this)->column_owner() == this &&
           columns_.extents->is_measured(column) &&
           !requested_size(columns_, column);
}

void table_view_base::measure_row(int row, unit height)
{
    rows_.extents->measure(row, height > 0 ? height : default_size);
}

unit table_view_base::column_offset(int column) const
{
    return static_cast<unit>(column_axis().extents->offset(column));
}

unit table_view_base::row_offset(int row) const
{
    return static_cast<unit>(row_axis().extents->offset(row));
}

void table_view_base::forget_sizes(axis& target)
{
    target.extents->reset(target.extents->count());
}

void table_view_base::sizes_changed()
{
    update_content_size();
    refresh();
    const auto self = item::tracking_from(this);
    sizes_changed_();
    if (self)
    {
        redraw();
    }
}

void table_view_base::update_content_size()
{
    total_width_ = static_cast<unit>(column_axis().extents->total());
    total_height_ = static_cast<unit>(row_axis().extents->total());
}

table_view_base::cell_range table_view_base::visible_cells() const
{
    cell_range result;
    const auto find = [](const detail::row_extents& extents, int count,
                         unit start, unit size, int& first, int& last) {
        const int limit = std::min(count, extents.count());
        first = last = 0;
        if (limit <= 0 || size <= 0)
        {
            return;
        }
        first = std::min(extents.row_at(start), limit - 1);
        // Only the spacing after it is left in view.
        if (first + 1 < limit && extents.size(first) > 0 &&
            extents.offset(first) + extents.size(first) <= start)
        {
            ++first;
        }
        last = first;
        while (last < limit &&
               (last == first || extents.offset(last) < start + size))
        {
            ++last;
        }
    };
    find(*row_axis().extents, *rows, *content_y, *height, result.first_row,
         result.last_row);
    find(*column_axis().extents, *columns, *content_x, *width,
         result.first_column, result.last_column);
    if (result.first_row == result.last_row ||
        result.first_column == result.last_column)
    {
        return {};
    }
    return result;
}

rect table_view_base::cell_rectangle(table_cell cell) const
{
    const auto& across = *column_axis().extents;
    const auto& down = *row_axis().extents;
    return {column_offset(cell.column), row_offset(cell.row),
            static_cast<unit>(std::max(0.0, across.size(cell.column))),
            static_cast<unit>(std::max(0.0, down.size(cell.row)))};
}

bool table_view_base::settle(table_cell anchor, point offset)
{
    const double width_before = *total_width_;
    const double height_before = *total_height_;
    for (auto* extents :
         {column_owner() == this ? columns_.extents.get() : nullptr,
          row_owner() == this ? rows_.extents.get() : nullptr})
    {
        const int index =
            extents == columns_.extents.get() ? anchor.column : anchor.row;
        if (extents && extents->all_measured_before(index))
        {
            extents->update_estimate();
        }
    }
    const unit dx = column_owner() == this
                        ? column_offset(anchor.column) - offset.x
                        : unit{0};
    const unit dy =
        row_owner() == this ? row_offset(anchor.row) - offset.y : unit{0};
    // The position has to stay inside the content the whole time.
    shift_content_position(std::min(dx, unit{0}), std::min(dy, unit{0}));
    update_content_size();
    shift_content_position(std::max(dx, unit{0}), std::max(dy, unit{0}));
    if (*total_width_ != width_before || *total_height_ != height_before)
    {
        sizes_changed_();
    }
    return dx != 0 || dy != 0;
}

void table_view_base::polish_delegate(item& delegate)
{
    delegate.polish_now();
}

void table_view_base::publish_range(const cell_range& range)
{
    const bool empty = range.first_row == range.last_row;
    top_row.set(empty ? -1 : range.first_row);
    bottom_row.set(empty ? -1 : range.last_row - 1);
    left_column.set(empty ? -1 : range.first_column);
    right_column.set(empty ? -1 : range.last_column - 1);
}

// ---- model

void table_view_base::reset_table(int row_count, int column_count)
{
    rows_.extents->reset(row_count);
    columns_.extents->reset(column_count);
    rows.set(row_count);
    columns.set(column_count);
    update_content_size();
    close_editor();
    anchor_ = {};
    change_selection({});
    move_current(*current_row < row_count ? *current_row : -1,
                 *current_column < column_count ? *current_column : -1);
}

void table_view_base::insert_into(axis& target, int first, int count)
{
    target.extents->insert(first, count);
    std::map<int, unit> moved;
    for (const auto& [index, size] : target.explicit_sizes)
    {
        moved[index >= first ? index + count : index] = size;
    }
    target.explicit_sizes = std::move(moved);
}

void table_view_base::remove_from(axis& target, int first, int count)
{
    target.extents->erase(first, count);
    std::map<int, unit> moved;
    for (const auto& [index, size] : target.explicit_sizes)
    {
        if (index < first || index >= first + count)
        {
            moved[index >= first ? index - count : index] = size;
        }
    }
    target.explicit_sizes = std::move(moved);
}

namespace {
int after_removal(int index, int first, int count)
{
    return index < first ? index : index < first + count ? -1 : index - count;
}
} // namespace

namespace {

// Moves the part of a span from `first` on, leaving a gap for new indexes.
template <typename Range>
void open_gap(std::vector<Range>& ranges, int Range::*begin, int Range::*end,
              int first, int count)
{
    std::vector<Range> split;
    for (auto& range : ranges)
    {
        if (range.*end <= first)
        {
            continue;
        }
        if (range.*begin < first)
        {
            auto rest = range;
            rest.*begin = first + count;
            rest.*end += count;
            split.push_back(rest);
            range.*end = first;
            continue;
        }
        range.*begin += count;
        range.*end += count;
    }
    ranges.insert(ranges.end(), split.begin(), split.end());
}

template <typename Range>
void close_gap(std::vector<Range>& ranges, int Range::*begin, int Range::*end,
               int first, int count)
{
    const auto moved = [&](int index) {
        return index <= first ? index : std::max(first, index - count);
    };
    for (auto& range : ranges)
    {
        range.*begin = moved(range.*begin);
        range.*end = moved(range.*end);
    }
    std::erase_if(
        ranges, [&](const Range& range) { return range.*begin >= range.*end; });
}

} // namespace

void table_view_base::insert_rows(int first, int count)
{
    widening_ = widens_with_rows_;
    if (editor_ && editing_cell->row >= first)
    {
        editing_cell.set(
            table_cell{editing_cell->row + count, editing_cell->column});
    }
    auto selection = selection_;
    open_gap(selection, &cell_range::first_row, &cell_range::last_row, first,
             count);
    change_selection(std::move(selection));
    anchor_.row += anchor_.row >= first ? count : 0;
    insert_into(rows_, first, count);
    rows.set(*rows + count);
    update_content_size();
    move_current(*current_row >= first ? *current_row + count : *current_row,
                 *current_column);
}

void table_view_base::remove_rows(int first, int count)
{
    if (editor_)
    {
        const int row = after_removal(editing_cell->row, first, count);
        row < 0 ? close_editor()
                : void(editing_cell.set(table_cell{row, editing_cell->column}));
    }
    auto selection = selection_;
    close_gap(selection, &cell_range::first_row, &cell_range::last_row, first,
              count);
    change_selection(std::move(selection));
    anchor_.row = after_removal(anchor_.row, first, count);
    remove_from(rows_, first, count);
    rows.set(*rows - count);
    update_content_size();
    move_current(after_removal(*current_row, first, count), *current_column);
}

void table_view_base::move_rows(int from, int to, int count)
{
    if (editor_)
    {
        editing_cell.set(table_cell{
            detail::moved_row_index(editing_cell->row, from, to, count),
            editing_cell->column});
    }
    // Rows that stay next to each other move as one.
    const int landing = to < from ? to : to + count;
    std::vector<cell_range> selection;
    for (const auto& range : selection_)
    {
        std::vector<int> edges{range.first_row, range.last_row};
        for (const int edge : {from, from + count, landing})
        {
            if (edge > range.first_row && edge < range.last_row)
            {
                edges.push_back(edge);
            }
        }
        std::ranges::sort(edges);
        for (std::size_t part = 0; part + 1 < edges.size(); ++part)
        {
            const int size = edges[part + 1] - edges[part];
            if (size > 0)
            {
                auto moved = range;
                moved.first_row =
                    detail::moved_row_index(edges[part], from, to, count);
                moved.last_row = moved.first_row + size;
                selection.push_back(moved);
            }
        }
    }
    change_selection(std::move(selection));
    if (anchor_.is_valid())
    {
        anchor_.row = detail::moved_row_index(anchor_.row, from, to, count);
    }
    rows_.extents->move(from, to, count);
    std::map<int, unit> moved;
    for (const auto& [index, size] : rows_.explicit_sizes)
    {
        moved[detail::moved_row_index(index, from, to, count)] = size;
    }
    rows_.explicit_sizes = std::move(moved);
    if (*current_row >= 0)
    {
        move_current(detail::moved_row_index(*current_row, from, to, count),
                     *current_column);
    }
}

void table_view_base::insert_columns(int first, int count)
{
    if (editor_ && editing_cell->column >= first)
    {
        editing_cell.set(
            table_cell{editing_cell->row, editing_cell->column + count});
    }
    auto selection = selection_;
    open_gap(selection, &cell_range::first_column, &cell_range::last_column,
             first, count);
    if (selection_behavior == select_rows)
    {
        for (auto& range : selection)
        {
            range.first_column = 0;
            range.last_column = *columns + count;
        }
        std::ranges::sort(selection, {}, &cell_range::first_row);
        const auto repeated = std::ranges::unique(
            selection, std::ranges::equal_to{}, &cell_range::first_row);
        selection.erase(repeated.begin(), repeated.end());
    }
    change_selection(std::move(selection));
    anchor_.column += anchor_.column >= first ? count : 0;
    insert_into(columns_, first, count);
    columns.set(*columns + count);
    update_content_size();
    move_current(*current_row, *current_column >= first
                                   ? *current_column + count
                                   : *current_column);
}

void table_view_base::remove_columns(int first, int count)
{
    if (editor_)
    {
        const int column = after_removal(editing_cell->column, first, count);
        column < 0
            ? close_editor()
            : void(editing_cell.set(table_cell{editing_cell->row, column}));
    }
    auto selection = selection_;
    close_gap(selection, &cell_range::first_column, &cell_range::last_column,
              first, count);
    change_selection(std::move(selection));
    anchor_.column = after_removal(anchor_.column, first, count);
    remove_from(columns_, first, count);
    columns.set(*columns - count);
    update_content_size();
    move_current(*current_row, after_removal(*current_column, first, count));
}

// ---- sizes

void table_view_base::set_column_width(int column, unit width)
{
    if (auto* owner = column_owner(); owner != this)
    {
        owner->set_column_width(column, width);
        return;
    }
    if (width < 0)
    {
        columns_.explicit_sizes.erase(column);
        columns_.extents->forget(column);
    }
    else
    {
        columns_.explicit_sizes[column] = width;
        set_size(columns_, column, width, *column_spacing);
    }
    sizes_changed();
}

void table_view_base::set_row_height(int row, unit height)
{
    if (auto* owner = row_owner(); owner != this)
    {
        owner->set_row_height(row, height);
        return;
    }
    if (height < 0)
    {
        rows_.explicit_sizes.erase(row);
        rows_.extents->forget(row);
    }
    else
    {
        rows_.explicit_sizes[row] = height;
        set_size(rows_, row, height, *row_spacing);
    }
    sizes_changed();
}

void table_view_base::clear_column_widths()
{
    auto* owner = column_owner();
    for (const auto& [column, width] :
         std::exchange(owner->columns_.explicit_sizes, {}))
    {
        owner->columns_.extents->forget(column);
    }
    owner->sizes_changed();
}

void table_view_base::clear_row_heights()
{
    auto* owner = row_owner();
    for (const auto& [row, height] :
         std::exchange(owner->rows_.explicit_sizes, {}))
    {
        owner->rows_.extents->forget(row);
    }
    owner->sizes_changed();
}

unit table_view_base::explicit_column_width(int column) const
{
    const auto& sizes = column_axis().explicit_sizes;
    const auto found = sizes.find(column);
    return found == sizes.end() ? unit{-1} : found->second;
}

unit table_view_base::explicit_row_height(int row) const
{
    const auto& sizes = row_axis().explicit_sizes;
    const auto found = sizes.find(row);
    return found == sizes.end() ? unit{-1} : found->second;
}

void table_view_base::set_column_width_provider(size_provider provider)
{
    columns_.provider = std::move(provider);
    forget_sizes(columns_);
    sizes_changed();
}

void table_view_base::set_row_height_provider(size_provider provider)
{
    rows_.provider = std::move(provider);
    forget_sizes(rows_);
    sizes_changed();
}

unit table_view_base::column_width(int column) const
{
    const auto& extents = *column_axis().extents;
    return extents.is_measured(column)
               ? static_cast<unit>(std::max(0.0, extents.size(column)))
               : unit{-1};
}

unit table_view_base::row_height(int row) const
{
    const auto& extents = *row_axis().extents;
    return extents.is_measured(row)
               ? static_cast<unit>(std::max(0.0, extents.size(row)))
               : unit{-1};
}

void table_view_base::force_layout()
{
    const table_cell first{std::max(0, *top_row), std::max(0, *left_column)};
    const point inside{*content_x - column_offset(first.column),
                       *content_y - row_offset(first.row)};
    if (column_owner() == this)
    {
        forget_sizes(columns_);
    }
    if (row_owner() == this)
    {
        forget_sizes(rows_);
    }
    sizes_changed();
    content_x.set_current_value(
        std::clamp(column_offset(first.column) + inside.x, unit{0},
                   std::max(unit{0}, *content_width - *width)));
    content_y.set_current_value(
        std::clamp(row_offset(first.row) + inside.y, unit{0},
                   std::max(unit{0}, *content_height - *height)));
}

// ---- position

void table_view_base::position_axis(bool vertical, int index,
                                    position_mode_t mode)
{
    auto& position = vertical ? content_y : content_x;
    const auto& extents =
        vertical ? *row_axis().extents : *column_axis().extents;
    if (index < 0 || index >= extents.count())
    {
        return;
    }
    const unit viewport = vertical ? *height : *width;
    if (mode == contain)
    {
        const auto start = static_cast<unit>(extents.offset(index));
        const auto size = static_cast<unit>(extents.size(index));
        if (start < *position || size > viewport)
        {
            mode = beginning;
        }
        else if (start + size > *position + viewport)
        {
            mode = end;
        }
        else
        {
            return;
        }
    }
    // Going there measures cells, which can move the place.
    constexpr int maximum_passes = 10;
    for (int pass = 0; pass < maximum_passes; ++pass)
    {
        const auto size = static_cast<unit>(extents.size(index));
        auto target = static_cast<unit>(extents.offset(index));
        if (mode == center)
        {
            target -= (viewport - size) / 2;
        }
        else if (mode == end)
        {
            target += size - viewport;
        }
        const unit total = vertical ? *content_height : *content_width;
        target =
            std::clamp(target, unit{0}, std::max(unit{0}, total - viewport));
        if (target == *position)
        {
            break;
        }
        position.set_current_value(target);
    }
}

void table_view_base::position_view_at_cell(table_cell cell,
                                            position_mode_t mode)
{
    position_axis(true, cell.row, mode);
    position_axis(false, cell.column, mode);
}

void table_view_base::position_view_at_row(int row, position_mode_t mode)
{
    position_axis(true, row, mode);
}

void table_view_base::position_view_at_column(int column, position_mode_t mode)
{
    position_axis(false, column, mode);
}

table_cell table_view_base::cell_at_position(unit x, unit y) const
{
    const auto find = [](const detail::row_extents& extents, int count,
                         unit position) {
        const int index = extents.row_at(position);
        return position >= 0 && index >= 0 && index < count &&
                       position < extents.offset(index) + extents.size(index)
                   ? index
                   : -1;
    };
    const table_cell result{find(*row_axis().extents, *rows, y),
                            find(*column_axis().extents, *columns, x)};
    return result.is_valid() ? result : table_cell{};
}

// ---- current cell

void table_view_base::move_current(int row, int column)
{
    const auto self = item::tracking_from(this);
    moving_current_ = true;
    current_row.set_current_value(row);
    if (self)
    {
        current_column.set_current_value(column);
    }
    if (self)
    {
        moving_current_ = false;
    }
}

void table_view_base::show_current()
{
    position_view_at_cell({*current_row, *current_column}, contain);
}

bool table_view_base::navigate(key_code key)
{
    int row = *current_row;
    int column = *current_column;
    const int last_row = *rows - 1;
    const int last_column = *columns - 1;
    const auto& down = *row_axis().extents;
    const auto row_beyond = [&](int direction) {
        // A page ends with the row a viewport away from the current one.
        const double distance = *height - down.size(row);
        return std::clamp(
            down.row_at(down.offset(row) + direction * std::max(0.0, distance)),
            0, last_row);
    };
    switch (key)
    {
    case key_code::up:
    case key_code::down:
    case key_code::left:
    case key_code::right:
        if (row < 0 || column < 0)
        {
            row = column = 0;
            break;
        }
        row += key == key_code::down ? 1 : key == key_code::up ? -1 : 0;
        column += key == key_code::right ? 1 : key == key_code::left ? -1 : 0;
        break;
    case key_code::home:
        column = 0;
        break;
    case key_code::end:
        column = last_column;
        break;
    case key_code::page_down:
        row = row_beyond(1);
        break;
    case key_code::page_up:
        row = row_beyond(-1);
        break;
    default:
        return false;
    }
    row = std::clamp(row, 0, last_row);
    column = std::clamp(column, 0, last_column);
    if (row == *current_row && column == *current_column)
    {
        return false;
    }
    move_current(row, column);
    show_current();
    return true;
}

// ---- editing

void table_view_base::install_editor(
    std::function<ptr<item>(table_cell)> create,
    std::function<void(table_cell, item&)> commit)
{
    close_editor();
    make_editor_ = std::move(create);
    commit_ = std::move(commit);
}

void table_view_base::set_editable(std::function<bool(table_cell)> editable)
{
    editable_ = std::move(editable);
}

bool table_view_base::is_editable(table_cell cell) const
{
    return make_editor_ && cell.is_valid() && cell.row < *rows &&
           cell.column < *columns && (!editable_ || editable_(cell));
}

bool table_view_base::edits_on_double_click(table_cell cell) const
{
    return (*edit_triggers & double_tapped) && is_editable(cell);
}

bool table_view_base::edit(table_cell cell)
{
    const auto self = item::tracking_from(this);
    commit_editor();
    if (!self || !is_editable(cell))
    {
        return false;
    }
    move_current(cell.row, cell.column);
    if (self)
    {
        show_current();
    }
    if (!self || !is_editable(cell))
    {
        return false;
    }
    auto created = make_editor_(cell);
    if (!self || !created)
    {
        return false;
    }
    created->z = 2;
    auto editor = retain_item(std::move(created));
    add(editor);
    editor_ = editor;
    editing_cell.set(cell);
    place_editor();
    update_cell_states();
    if (!self || !editor || editor_ != editor)
    {
        return self && editor_;
    }
    editor->force_active_focus();
    if (self && editor && editor_ == editor)
    {
        // An editor with parts of its own is a focus scope, so this means
        // that the focus left all of it.
        editor_focus_ =
            editor->active_focus.value_changed().connect([this](bool active) {
                if (!active)
                {
                    commit_editor();
                }
            });
    }
    return static_cast<bool>(self);
}

void table_view_base::place_editor()
{
    if (editor_)
    {
        const auto place = editor_rectangle(*editing_cell);
        editor_->x = place.x;
        editor_->y = place.y;
        editor_->width = place.width;
        editor_->height = place.height;
    }
}

void table_view_base::commit_editor()
{
    if (!editor_)
    {
        return;
    }
    const auto self = item::tracking_from(this);
    // Closing first keeps a changed model from touching this editor again.
    const auto editor = editor_;
    const auto cell = *editing_cell;
    const auto commit = commit_;
    remove_editor();
    if (self && editor && commit)
    {
        commit(cell, *editor);
    }
}

void table_view_base::close_editor()
{
    if (editor_)
    {
        remove_editor();
    }
}

void table_view_base::remove_editor()
{
    const auto self = item::tracking_from(this);
    editor_focus_.disconnect();
    const auto editor = std::exchange(editor_, {});
    // It may be one of its own handlers that closes the editor.
    closed_editors_.push_back(editor);
    set_polish_needed();
    const bool had_focus = *editor->active_focus;
    editing_cell.set(table_cell{});
    if (self && editor)
    {
        editor->visible = false;
    }
    if (self && had_focus)
    {
        force_active_focus();
    }
    if (self)
    {
        update_cell_states();
    }
}

void table_view_base::polish()
{
    flickable::polish();
    for (const auto& editor : std::exchange(closed_editors_, {}))
    {
        take_retained_item(editor).reset();
    }
    cleanup_children();
}

void table_view_base::edit_next(table_cell from, int step)
{
    for (auto cell = from;;)
    {
        cell.column += step;
        if (cell.column < 0 || cell.column >= *columns)
        {
            cell.row += step;
            cell.column = step > 0 ? 0 : *columns - 1;
        }
        if (cell.row < 0 || cell.row >= *rows)
        {
            return;
        }
        if (column_width(cell.column) != 0 && is_editable(cell))
        {
            edit(cell);
            return;
        }
    }
}

// Keys that the editor let through.
bool table_view_base::handle_editor_key(key_event& ev)
{
    const bool shift =
        (ev.modifiers & key_modifiers::shift) != key_modifiers::none;
    switch (ev.key)
    {
    case key_code::return_key:
    case key_code::return2:
    case key_code::keypad_enter:
        commit_editor();
        return true;
    case key_code::escape:
        close_editor();
        return true;
    case key_code::tab:
    {
        const auto self = item::tracking_from(this);
        const auto cell = *editing_cell;
        commit_editor();
        if (self)
        {
            edit_next(cell, shift ? -1 : 1);
        }
        return true;
    }
    default:
        return false;
    }
}

bool table_view_base::handle_edit_key(key_event& ev)
{
    const table_cell cell{*current_row, *current_column};
    if (!is_editable(cell))
    {
        return false;
    }
    switch (ev.key)
    {
    case key_code::return_key:
    case key_code::return2:
    case key_code::keypad_enter:
    case key_code::f2:
        return (*edit_triggers & edit_key_pressed) && edit(cell);
    default:
        break;
    }
    const auto commands =
        key_modifiers::control | key_modifiers::alt | key_modifiers::meta;
    if (!(*edit_triggers & any_key_pressed) || ev.text.empty() ||
        (ev.modifiers & commands) != key_modifiers::none || !edit(cell))
    {
        return false;
    }
    // Text input was off while the key went down, so the letter would be lost.
    if (auto* owner = scene())
    {
        text_input_event typed;
        typed.text = ev.text;
        owner->send_text_input_event(typed);
    }
    return true;
}

// ---- selection

void table_cell_state::update(item& delegate, bool is_selected, bool is_current,
                              bool is_edited)
{
    // A handler may destroy the delegate together with this.
    const auto alive = item::tracking_from(&delegate);
    selected.set(is_selected);
    if (alive)
    {
        current.set(is_current);
    }
    if (alive)
    {
        editing.set(is_edited);
    }
}

void table_view_base::apply_state(item& delegate, table_cell cell) const
{
    delegate.attached<table_cell_state>().update(
        delegate, is_selected(cell),
        cell.row == *current_row && cell.column == *current_column,
        editor_ && cell == *editing_cell);
}

bool table_view_base::is_selected(table_cell cell) const
{
    return std::ranges::any_of(selection_, [&](const cell_range& range) {
        return range.contains(cell);
    });
}

void table_view_base::change_selection(std::vector<cell_range> next)
{
    const auto same = [](const cell_range& a, const cell_range& b) {
        return a.first_row == b.first_row && a.last_row == b.last_row &&
               a.first_column == b.first_column &&
               a.last_column == b.last_column;
    };
    if (std::ranges::equal(selection_, next, same))
    {
        return;
    }
    const auto self = item::tracking_from(this);
    selection_ = std::move(next);
    update_cell_states();
    if (self)
    {
        selection_changed();
    }
}

void table_view_base::cut(std::vector<cell_range>& from, const cell_range& hole)
{
    std::vector<cell_range> rest;
    for (const auto& range : from)
    {
        const cell_range shared{std::max(range.first_row, hole.first_row),
                                std::min(range.last_row, hole.last_row),
                                std::max(range.first_column, hole.first_column),
                                std::min(range.last_column, hole.last_column)};
        if (shared.first_row >= shared.last_row ||
            shared.first_column >= shared.last_column)
        {
            rest.push_back(range);
            continue;
        }
        const auto keep = [&](const cell_range& part) {
            if (part.first_row < part.last_row &&
                part.first_column < part.last_column)
            {
                rest.push_back(part);
            }
        };
        keep({range.first_row, shared.first_row, range.first_column,
              range.last_column});
        keep({shared.last_row, range.last_row, range.first_column,
              range.last_column});
        keep({shared.first_row, shared.last_row, range.first_column,
              shared.first_column});
        keep({shared.first_row, shared.last_row, shared.last_column,
              range.last_column});
    }
    from = std::move(rest);
}

table_view_base::cell_range
    table_view_base::selection_between(table_cell first, table_cell last) const
{
    if (selection_mode == single_selection)
    {
        first = last;
    }
    cell_range result{std::min(first.row, last.row),
                      std::max(first.row, last.row) + 1,
                      std::min(first.column, last.column),
                      std::max(first.column, last.column) + 1};
    if (selection_behavior == select_rows)
    {
        result.first_column = 0;
        result.last_column = *columns;
    }
    else if (selection_behavior == select_columns)
    {
        result.first_row = 0;
        result.last_row = *rows;
    }
    return result;
}

void table_view_base::select(table_cell first, table_cell last,
                             selection_command_t command)
{
    const auto exists = [this](table_cell cell) {
        return cell.is_valid() && cell.row < *rows && cell.column < *columns;
    };
    if (selection_behavior == selection_disabled || !exists(first) ||
        !exists(last))
    {
        return;
    }
    const auto range = selection_between(first, last);
    auto next = selection_;
    const bool removes =
        command == deselect || (command == toggle && is_selected(last));
    if (command == clear_and_select ||
        (!removes && selection_mode != extended_selection))
    {
        next.clear();
    }
    cut(next, range);
    if (!removes)
    {
        next.push_back(range);
    }
    change_selection(std::move(next));
}

void table_view_base::select_all()
{
    if (*rows > 0 && *columns > 0 && selection_mode != single_selection)
    {
        select({0, 0}, {*rows - 1, *columns - 1});
    }
}

void table_view_base::clear_selection()
{
    anchor_ = {};
    change_selection({});
}

std::vector<table_cell> table_view_base::selected_cells() const
{
    std::vector<table_cell> result;
    for (const auto& range : selection_)
    {
        for (int row = range.first_row; row < range.last_row; ++row)
        {
            for (int column = range.first_column; column < range.last_column;
                 ++column)
            {
                result.push_back({row, column});
            }
        }
    }
    std::ranges::sort(result);
    return result;
}

std::vector<int> table_view_base::selected_rows() const
{
    std::vector<int> result;
    for (const auto& range : selection_)
    {
        for (int row = range.first_row; row < range.last_row; ++row)
        {
            result.push_back(row);
        }
    }
    std::ranges::sort(result);
    const auto repeated = std::ranges::unique(result);
    result.erase(repeated.begin(), repeated.end());
    return result;
}

void table_view_base::click_selection(table_cell cell, key_modifiers modifiers)
{
    if (!select_by_mouse || selection_behavior == selection_disabled)
    {
        clear_selection();
        return;
    }
    const auto holds = [&](key_modifiers key) {
        return (modifiers & key) != key_modifiers::none;
    };
    if (holds(key_modifiers::shift) && selection_mode != single_selection)
    {
        if (!anchor_.is_valid())
        {
            anchor_ = {*current_row, *current_column};
        }
        if (!anchor_.is_valid())
        {
            anchor_ = cell;
        }
        select(anchor_, cell);
        return;
    }
    anchor_ = cell;
    select(cell, cell,
           holds(key_modifiers::control | key_modifiers::meta)
               ? toggle
               : clear_and_select);
}

void table_view_base::drag_selection(point content, bool adds)
{
    const auto index_at = [](const detail::row_extents& extents, int count,
                             unit position) {
        return std::clamp(extents.row_at(std::max(unit{0}, position)), 0,
                          count - 1);
    };
    if (*rows == 0 || *columns == 0)
    {
        return;
    }
    const table_cell cell{
        index_at(*row_axis().extents, *rows, content.y),
        index_at(*column_axis().extents, *columns, content.x)};
    if (!selecting_)
    {
        selecting_ = true;
        anchor_ = {
            index_at(*row_axis().extents, *rows, press_.y + *content_y),
            index_at(*column_axis().extents, *columns, press_.x + *content_x)};
        selection_before_drag_ = adds && selection_mode == extended_selection
                                     ? selection_
                                     : std::vector<cell_range>{};
    }
    auto next = selection_before_drag_;
    const auto range = selection_between(anchor_, cell);
    cut(next, range);
    next.push_back(range);
    const auto self = item::tracking_from(this);
    change_selection(std::move(next));
    if (self)
    {
        move_current(cell.row, cell.column);
    }
    if (self)
    {
        show_current();
    }
}

// ---- following another view

void table_view_base::follow_sync_view()
{
    sync_connections_.clear();
    const auto other = *sync_view;
    if (other.get() == this)
    {
        sync_view = tracking_ptr<table_view_base>{};
        return;
    }
    if (other)
    {
        const auto link = [this](property<unit>& own, property<unit>& source) {
            sync_connections_.push_back(source.value_changed().connect(
                [&own](unit value) { own.set_current_value(value); }));
            sync_connections_.push_back(own.value_changed().connect(
                [&source](unit value) { source.set_current_value(value); }));
        };
        sync_connections_.push_back(other->sizes_changed_.connect([this] {
            update_content_size();
            refresh();
        }));
        update_content_size();
        if (*sync_direction & sync_horizontally)
        {
            content_x.set_current_value(*other->content_x);
            link(content_x, other->content_x);
        }
        if (*sync_direction & sync_vertically)
        {
            content_y.set_current_value(*other->content_y);
            link(content_y, other->content_y);
        }
        sync_connections_.push_back(
            (*sync_view).before_destroyed().connect([this] {
                sync_view = tracking_ptr<table_view_base>{};
            }));
    }
    update_content_size();
    refresh();
}

// ---- pointer

int table_view_base::border_at(const axis& from, unit position) const
{
    const auto& extents = *from.extents;
    const int index = extents.row_at(position);
    if (index < 0 || position < 0)
    {
        return -1;
    }
    const double end = extents.offset(index) + extents.size(index);
    if (std::abs(position - end) <= border_reach)
    {
        return index;
    }
    // The border before this one belongs to the previous visible index.
    if (position - extents.offset(index) <= border_reach)
    {
        for (int previous = index - 1; previous >= 0; --previous)
        {
            if (extents.size(previous) > 0)
            {
                return previous;
            }
        }
    }
    return -1;
}

void table_view_base::update_resize_cursor(point content)
{
    const bool column =
        resizable_columns && border_at(column_axis(), content.x) >= 0;
    const bool row = resizable_rows && border_at(row_axis(), content.y) >= 0;
    if (resizable_columns || resizable_rows)
    {
        cursor_shape = column ? circle::cursor_shape::split_h_cursor
                       : row  ? circle::cursor_shape::split_v_cursor
                              : circle::cursor_shape::arrow_cursor;
    }
}

void table_view_base::on_event(event& ev)
{
    if (ev.type != event_type::pointer || !*enabled)
    {
        flickable::on_event(ev);
        return;
    }
    const auto [x, y] =
        map_to_local(ev.pointer.position.x, ev.pointer.position.y);
    const point content{x + *content_x, y + *content_y};
    const bool left = ev.pointer.button == mouse_button::left;
    const auto self = item::tracking_from(this);
    const bool resizing = resized_column_ >= 0 || resized_row_ >= 0;
    const bool adds =
        (ev.pointer.modifiers &
         (key_modifiers::control | key_modifiers::meta)) != key_modifiers::none;
    switch (ev.pointer.type)
    {
    case pointer_event_type::press:
        if (!left)
        {
            break;
        }
        commit_editor();
        if (!self)
        {
            return;
        }
        press_ = {x, y};
        pressed_ = true;
        double_click_ = ev.pointer.click_count == 2;
        resized_column_ =
            resizable_columns ? border_at(column_axis(), content.x) : -1;
        resized_row_ = resizable_rows && resized_column_ < 0
                           ? border_at(row_axis(), content.y)
                           : -1;
        if (resized_column_ >= 0 || resized_row_ >= 0)
        {
            const auto cell = cell_rectangle(
                {std::max(0, resized_row_), std::max(0, resized_column_)});
            resize_start_ = resized_column_ >= 0 ? cell.width : cell.height;
            pressed_ = false;
            ev.pointer.accepted = true;
            return;
        }
        selects_by_drag_ = select_by_mouse && pointer_navigation_enabled &&
                           selection_behavior != selection_disabled &&
                           ev.pointer.device == pointer_device_type::mouse;
        if (selects_by_drag_)
        {
            cancel_flick();
            ev.pointer.accepted = true;
            return;
        }
        break;
    case pointer_event_type::move:
        if (resized_column_ >= 0)
        {
            set_column_width(
                resized_column_,
                std::max(minimum_dragged_size, resize_start_ + x - press_.x));
            return;
        }
        if (resized_row_ >= 0)
        {
            set_row_height(
                resized_row_,
                std::max(minimum_dragged_size, resize_start_ + y - press_.y));
            return;
        }
        if (std::hypot(x - press_.x, y - press_.y) >= drag_threshold)
        {
            if (pressed_ && selects_by_drag_)
            {
                selecting_ = false;
            }
            pressed_ = false;
        }
        if (selects_by_drag_)
        {
            if (!pressed_)
            {
                drag_selection(content, adds);
            }
            return;
        }
        update_resize_cursor(content);
        break;
    case pointer_event_type::release:
        if (resizing && left)
        {
            resized_column_ = resized_row_ = -1;
            return;
        }
        if (left)
        {
            selects_by_drag_ = selecting_ = false;
        }
        break;
    case pointer_event_type::cancel:
        pressed_ = selects_by_drag_ = selecting_ = false;
        resized_column_ = resized_row_ = -1;
        break;
    }
    flickable::on_event(ev);
    if (!self || ev.pointer.type != pointer_event_type::release || !left ||
        !std::exchange(pressed_, false))
    {
        return;
    }
    const auto cell = cell_at_position(content.x, content.y);
    if (!cell.is_valid())
    {
        return;
    }
    const bool was_current = cell == table_cell{*current_row, *current_column};
    const auto place = cell_rectangle(cell);
    if (handle_click(cell, {content.x - place.x, content.y - place.y},
                     double_click_) ||
        !self)
    {
        return;
    }
    take_click(cell, ev.pointer.modifiers, circle::focus_reason::mouse);
    if (self &&
        (double_click_ ? edits_on_double_click(cell)
                       : was_current && (*edit_triggers & selected_tapped) &&
                             is_editable(cell)))
    {
        edit(cell);
    }
}

void table_view_base::take_click(table_cell cell, key_modifiers modifiers,
                                 circle::focus_reason reason)
{
    const auto self = item::tracking_from(this);
    if (pointer_navigation_enabled)
    {
        if (key_navigation_enabled)
        {
            force_active_focus(reason);
        }
        if (self)
        {
            click_selection(cell, modifiers);
        }
        if (self)
        {
            move_current(cell.row, cell.column);
        }
        if (self)
        {
            show_current();
        }
    }
    if (self)
    {
        cell_clicked(cell);
    }
}

void table_view_base::cancel_pointer_state()
{
    pressed_ = selects_by_drag_ = selecting_ = false;
    resized_column_ = resized_row_ = -1;
    flickable::cancel_pointer_state();
}

void table_view_base::describe_accessibility(
    accessible_description& description) const
{
    flickable::describe_accessibility(description);
    description.role =
        is_tree() ? accessible_role::tree : accessible_role::table;
    description.row_count = *rows;
    description.column_count = *columns;
}

accessible_role table_view_base::cell_role() const
{
    return accessible_role::cell;
}

void table_view_base::collect_accessible_children(
    std::vector<accessible_node>& nodes) const
{
    const auto united = [](const rect& a, const rect& b) {
        const float left = std::min(a.x, b.x);
        const float top = std::min(a.y, b.y);
        return rect{left, top, std::max(a.x + a.width, b.x + b.width) - left,
                    std::max(a.y + a.height, b.y + b.height) - top};
    };
    std::vector<const item*> placed;
    for (int row = *top_row; row >= 0 && row <= *bottom_row; ++row)
    {
        accessible_node line;
        line.role = accessible_role::row;
        line.row = row;
        bool all_selected = true;
        if (is_tree())
        {
            const auto outline = outline_of(row);
            line.depth = outline.depth;
            if (outline.expandable)
            {
                line.states |= accessible_state::expandable;
            }
            if (outline.expanded)
            {
                line.states |= accessible_state::expanded;
            }
        }
        for (int column = *left_column; column <= *right_column; ++column)
        {
            const table_cell place{row, column};
            const auto instance = instance_at(place);
            if (!instance)
            {
                continue;
            }
            placed.push_back(instance.get());
            // Takes the description of a delegate that is no more than the
            // cell, and keeps any other one inside of it.
            std::vector<accessible_node> content;
            auto described = describe(*instance);
            const bool is_cell = described.role == accessible_role::no_role ||
                                 described.role == cell_role();
            if (is_cell)
            {
                instance->collect_accessible_children(content);
            }
            else
            {
                collect_accessible(*instance, content);
                described = {};
            }
            accessible_node cell;
            static_cast<accessible_description&>(cell) = std::move(described);
            cell.role = cell_role();
            cell.row = row;
            cell.column = column;
            cell.source = instance;
            const auto [left, top] = instance->map_to_scene(0, 0);
            const auto [right, bottom] =
                instance->map_to_scene(*instance->width, *instance->height);
            cell.bounds = united({left, top, 0, 0}, {right, bottom, 0, 0});
            cell.actions |= accessible_action::press;
            if (column == 0 &&
                has_state(line.states, accessible_state::expandable))
            {
                cell.actions |= accessible_action::toggle;
            }
            if (selection_behavior != selection_disabled)
            {
                cell.states |= accessible_state::selectable;
            }
            if (is_selected(place))
            {
                cell.states |= accessible_state::selected;
            }
            else
            {
                all_selected = false;
            }
            if (active_focus &&
                place == table_cell{*current_row, *current_column})
            {
                cell.states |= accessible_state::focused;
            }
            if (editor_ && place == *editing_cell)
            {
                collect_accessible(*editor_, content);
            }
            cell.children = std::move(content);
            line.bounds = line.children.empty()
                              ? cell.bounds
                              : united(line.bounds, cell.bounds);
            line.children.push_back(std::move(cell));
        }
        if (line.children.empty())
        {
            continue;
        }
        if (selection_behavior == select_rows)
        {
            line.states |= accessible_state::selectable;
            if (all_selected)
            {
                line.states |= accessible_state::selected;
            }
        }
        nodes.push_back(std::move(line));
    }
    for (const auto& child : children())
    {
        if (child && child != editor_ &&
            std::ranges::find(placed, child.get()) == placed.end())
        {
            collect_accessible(*child, nodes);
        }
    }
}

bool table_view_base::perform_child_accessibility_action(
    item& child, accessible_action action)
{
    for (int row = *top_row; row >= 0 && row <= *bottom_row; ++row)
    {
        for (int column = *left_column; column <= *right_column; ++column)
        {
            if (instance_at({row, column}).get() != &child)
            {
                continue;
            }
            if (action == accessible_action::press)
            {
                take_click({row, column}, key_modifiers::none,
                           circle::focus_reason::other);
                return true;
            }
            if (action == accessible_action::toggle && column == 0 &&
                outline_of(row).expandable)
            {
                toggle_row(row);
                return true;
            }
            return false;
        }
    }
    return false;
}

} // namespace circle
