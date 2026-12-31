#include <circle/accessibility.hpp>
#include <circle/table_view.hpp>

#include <circle/reactive/bind.hpp>
#include <circle/scene.hpp>

#include "private/row_extents.hpp"

#include <algorithm>
#include <cmath>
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
    key_pressed.connect_own([this](key_event& ev) {
        if (key_navigation_enabled && *enabled && *rows > 0 && *columns > 0 &&
            navigate(ev.key))
        {
            ev.accepted = true;
        }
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

void table_view_base::insert_rows(int first, int count)
{
    insert_into(rows_, first, count);
    rows.set(*rows + count);
    update_content_size();
    move_current(*current_row >= first ? *current_row + count : *current_row,
                 *current_column);
}

void table_view_base::remove_rows(int first, int count)
{
    remove_from(rows_, first, count);
    rows.set(*rows - count);
    update_content_size();
    move_current(after_removal(*current_row, first, count), *current_column);
}

void table_view_base::move_rows(int from, int to, int count)
{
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
    insert_into(columns_, first, count);
    columns.set(*columns + count);
    update_content_size();
    move_current(*current_row, *current_column >= first
                                   ? *current_column + count
                                   : *current_column);
}

void table_view_base::remove_columns(int first, int count)
{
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
    switch (ev.pointer.type)
    {
    case pointer_event_type::press:
        if (!left)
        {
            break;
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
            pressed_ = false;
        }
        update_resize_cursor(content);
        break;
    case pointer_event_type::release:
        if (resizing && left)
        {
            resized_column_ = resized_row_ = -1;
            return;
        }
        break;
    case pointer_event_type::cancel:
        pressed_ = false;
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
    const auto place = cell_rectangle(cell);
    if (handle_click(cell, {content.x - place.x, content.y - place.y},
                     double_click_) ||
        !self)
    {
        return;
    }
    if (pointer_navigation_enabled)
    {
        if (key_navigation_enabled)
        {
            force_active_focus(circle::focus_reason::mouse);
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
    pressed_ = false;
    resized_column_ = resized_row_ = -1;
    flickable::cancel_pointer_state();
}

void table_view_base::describe_accessibility(
    accessible_description& description) const
{
    flickable::describe_accessibility(description);
    description.role = accessible_role::list;
}

} // namespace circle
