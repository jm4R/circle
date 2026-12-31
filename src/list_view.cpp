#include <circle/accessibility.hpp>
#include <circle/list_view.hpp>

#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/row_extents.hpp"

#include <algorithm>
#include <cmath>

namespace circle {

list_view_base::list_view_base()
    : rows_{std::make_unique<detail::row_extents>()}
{
    key_navigation_enabled = BIND_EQ(interactive);

    // Only the scrolling axis gets a content size; the other stays 0, so
    // flickable clamps it to no scrolling at all. flickable also clamps the
    // scroll position whenever these change, so resizing the model or
    // flipping the orientation keeps it in bounds for free.
    content_height = BIND((content_extent_, extent), (orientation, o),
                          o == list_view_base::vertical ? extent : unit{0});
    content_width = BIND((content_extent_, extent), (orientation, o),
                         o == list_view_base::horizontal ? extent : unit{0});

    auto on_change = [this] {
        update_edges();
        update_visible();
        redraw();
    };
    content_x.value_changed().connect(on_change);
    content_y.value_changed().connect(on_change);
    width.value_changed().connect(on_change);
    height.value_changed().connect(on_change);
    cell_size.value_changed().connect([this, on_change] {
        update_row_mode();
        on_change();
    });
    current_label_at_start.value_changed().connect(on_change);
    spacing.value_changed().connect([this, on_change](unit value) {
        const int first = first_visible_row();
        const unit before = row_offset(first);
        rows_->set_spacing(value);
        settle_rows(first, before);
        on_change();
    });

    orientation.value_changed().connect([this] {
        reset_items();
        update_edges();
        update_content_extent();
        update_visible();
        redraw();
    });

    current_index.value_changed().connect([this] {
        if (repairing_current_)
        {
            return;
        }
        current_index_assigned_ = true;
        refresh_current();
        position_view_at_index(*current_index, contain);
    });

    key_pressed.connect_own([this](key_event& ev) {
        if (!key_navigation_enabled || !enabled || *count == 0)
        {
            return;
        }
        const auto previous = is_vertical() ? key_code::up : key_code::left;
        const auto next = is_vertical() ? key_code::down : key_code::right;
        if (ev.key != previous && ev.key != next)
        {
            return;
        }
        const int before = *current_index;
        if (ev.key == next)
        {
            increment_current_index();
        }
        else
        {
            decrement_current_index();
        }
        ev.accepted = *current_index != before;
    });
}

list_view_base::~list_view_base() = default;

void list_view_base::increment_current_index()
{
    const int size = *count;
    if (size == 0)
    {
        return;
    }
    if (*current_index + 1 < size)
    {
        current_index.set_current_value(*current_index + 1);
    }
    else if (key_navigation_wraps)
    {
        current_index.set_current_value(0);
    }
}

void list_view_base::decrement_current_index()
{
    const int size = *count;
    if (size == 0)
    {
        return;
    }
    if (*current_index > 0)
    {
        current_index.set_current_value(std::min(*current_index, size) - 1);
    }
    else if (key_navigation_wraps)
    {
        current_index.set_current_value(size - 1);
    }
}

rect list_view_base::cell_rectangle(int index) const
{
    const unit label = label_size_at(index);
    const unit offset = row_offset(index) + label;
    const unit extent = static_cast<unit>(rows_->size(index)) - label;
    if (is_vertical())
    {
        return {0, offset, *width, extent};
    }
    return {offset, 0, extent, *height};
}

void list_view_base::position_view_at_index(int index, position_mode_t mode)
{
    const auto edge = target_edge(index, mode);
    if (!edge)
    {
        return;
    }
    // Moving there measures rows, which can change where the index is.
    constexpr int maximum_passes = 10;
    auto& position = is_vertical() ? content_y : content_x;
    for (int pass = 0; pass < maximum_passes; ++pass)
    {
        const unit target = position_for(index, *edge);
        if (target == *position)
        {
            break;
        }
        position.set_current_value(target);
        if (!measures_rows())
        {
            break;
        }
    }
}

std::optional<list_view_base::position_mode_t>
    list_view_base::target_edge(int index, position_mode_t mode) const
{
    if (index < 0 || index >= *count)
    {
        return std::nullopt;
    }
    if (mode != ensure_visible && mode != contain)
    {
        return mode;
    }
    const unit viewport = is_vertical() ? *height : *width;
    const unit scroll = is_vertical() ? *content_y : *content_x;
    const unit start = row_offset(index) - covered_at_start(index);
    const unit extent =
        static_cast<unit>(rows_->size(index)) + covered_at_start(index);
    const unit finish = start + extent;
    if (mode == ensure_visible && finish > scroll && start < scroll + viewport)
    {
        return std::nullopt;
    }
    if (viewport <= 0 || start < scroll ||
        (mode == contain && extent > viewport))
    {
        return beginning;
    }
    return finish > scroll + viewport ? std::optional{end} : std::nullopt;
}

unit list_view_base::position_for(int index, position_mode_t edge) const
{
    const unit viewport = is_vertical() ? *height : *width;
    const unit extent = static_cast<unit>(rows_->size(index));
    unit target = row_offset(index);
    if (edge == beginning)
    {
        target -= covered_at_start(index);
    }
    if (edge == center)
    {
        target -= (viewport - extent) / 2;
    }
    else if (edge == end)
    {
        target += extent - viewport;
    }
    const unit total = is_vertical() ? *content_height : *content_width;
    return std::clamp(target, unit{0}, std::max(unit{0}, total - viewport));
}

void list_view_base::update_row_mode()
{
    rows_->set_fixed_size(has_sections() ? unit{0} : *cell_size);
    update_content_extent();
}

bool list_view_base::measures_rows() const
{
    return !rows_->is_fixed();
}

unit list_view_base::row_offset(int index) const
{
    return header_.extent + static_cast<unit>(rows_->offset(index));
}

int list_view_base::first_visible_row() const
{
    const unit scroll =
        (is_vertical() ? *content_y : *content_x) - header_.extent;
    const int row = rows_->row_at(scroll);
    // Only the spacing after this row is left in view.
    return row >= 0 && row + 1 < rows_->count() && *spacing > 0 &&
                   rows_->offset(row) + rows_->size(row) <= scroll
               ? row + 1
               : row;
}

bool list_view_base::starts_in_view(int index) const
{
    const unit end = is_vertical() ? *content_y + *height : *content_x + *width;
    return measures_rows() ? row_offset(index) < end : row_offset(index) <= end;
}

void list_view_base::polish_delegate(item& delegate)
{
    constexpr int maximum_passes = 10;
    for (int pass = 0; pass < maximum_passes && delegate.has_pending_polish();
         ++pass)
    {
        delegate.polish_subtree();
    }
}

void list_view_base::measure_row(int index, unit size)
{
    rows_->measure(index, size);
}

void list_view_base::reset_rows(int size)
{
    rows_->reset(size);
    count.set(size);
    update_content_extent();
}

unit list_view_base::insert_rows(int first, int added)
{
    const int anchor = first_visible_row();
    const unit before = row_offset(std::max(anchor, 0));
    rows_->insert(first, added);
    count.set(rows_->count());
    if (first >= anchor)
    {
        update_content_extent();
        return 0;
    }
    return move_content(row_offset(anchor + added) - before);
}

unit list_view_base::remove_rows(int first, int removed)
{
    const int anchor = first_visible_row();
    const unit before = row_offset(std::max(anchor, 0));
    rows_->erase(first, removed);
    count.set(rows_->count());
    if (first >= anchor)
    {
        update_content_extent();
        return 0;
    }
    return move_content(row_offset(std::max(first, anchor - removed)) - before);
}

unit list_view_base::move_rows(int from, int to, int moved)
{
    int anchor = first_visible_row();
    const unit before = row_offset(anchor);
    rows_->move(from, to, moved);
    // The same rules as for removing the rows and inserting them elsewhere.
    if (from < anchor)
    {
        anchor = std::max(from, anchor - moved);
    }
    if (to < anchor)
    {
        anchor += moved;
    }
    return move_content(row_offset(anchor) - before);
}

unit list_view_base::settle_rows(int anchor, unit offset)
{
    if (measures_rows() && rows_->all_measured_before(std::max(anchor, 0)))
    {
        rows_->update_estimate();
    }
    return anchor < 0 ? unit{0} : move_content(row_offset(anchor) - offset);
}

unit list_view_base::move_content(unit delta)
{
    // The position has to stay inside the content the whole time.
    const auto move = [&] {
        shift_content_position(is_vertical() ? 0 : delta,
                               is_vertical() ? delta : 0);
        if (auto* highlight = highlight_item->get())
        {
            if (highlight_motion_)
            {
                highlight_motion_->stop();
            }
            auto& position = is_vertical() ? highlight->y : highlight->x;
            position = *position + delta;
        }
    };
    if (delta < 0)
    {
        move();
    }
    update_content_extent();
    if (delta > 0)
    {
        move();
    }
    return delta;
}

void list_view_base::update_content_extent()
{
    const unit rows_end = header_.extent + static_cast<unit>(rows_->total());
    content_extent_ = rows_end + footer_.extent;
    if (auto* footer = footer_item->get())
    {
        (is_vertical() ? footer->y : footer->x) = rows_end;
    }
}

bool list_view_base::correct_position()
{
    if (!measures_rows() || !reset_edge_ || !has_current_row())
    {
        return false;
    }
    auto& position = is_vertical() ? content_y : content_x;
    const unit target = position_for(*current_index, *reset_edge_);
    if (target == *position)
    {
        return false;
    }
    position.set_current_value(target);
    return true;
}

void list_view_base::position_view_at_beginning()
{
    // Measuring rows on the way can move the position.
    constexpr int maximum_passes = 10;
    auto& position = is_vertical() ? content_y : content_x;
    for (int pass = 0; pass < maximum_passes && *position != 0; ++pass)
    {
        position.set_current_value(0);
    }
}

void list_view_base::position_view_at_end()
{
    constexpr int maximum_passes = 10;
    auto& position = is_vertical() ? content_y : content_x;
    for (int pass = 0; pass < maximum_passes; ++pass)
    {
        const unit viewport = is_vertical() ? *height : *width;
        const unit target = std::max(unit{0}, *content_extent_ - viewport);
        if (target == *position)
        {
            return;
        }
        position.set_current_value(target);
    }
}

void list_view_base::install_edge(
    edge_item& edge, readonly_property<item_ptr, list_view_base>& shown,
    ptr<item> created)
{
    edge.connections.clear();
    if (auto previous = take_retained_item(*shown))
    {
        detach_child(*shown);
        shown.set(item_ptr{});
    }
    if (created)
    {
        auto tracked = retain_item(std::move(created));
        add(tracked);
        shown.set(tracked);
        for (auto* size : {&tracked->width, &tracked->height})
        {
            edge.connections.push_back(
                size->value_changed().connect([this] { set_polish_needed(); }));
        }
    }
    update_edges();
}

void list_view_base::update_edges()
{
    const auto measure = [this](edge_item& edge, const item_ptr& shown) {
        const unit before = edge.extent;
        edge.extent = 0;
        if (shown)
        {
            (is_vertical() ? shown->x : shown->y) = 0;
            (is_vertical() ? shown->width : shown->height) =
                is_vertical() ? *width : *height;
            polish_delegate(*shown);
            edge.extent = is_vertical() ? *shown->height : *shown->width;
        }
        return edge.extent - before;
    };
    const unit scroll = is_vertical() ? *content_y : *content_x;
    const unit header_change = measure(header_, *header_item);
    const unit footer_change = measure(footer_, *footer_item);
    if (auto* header = header_item->get())
    {
        (is_vertical() ? header->y : header->x) = 0;
    }
    if (header_change == 0 && footer_change == 0)
    {
        return;
    }
    // Like Qt, the rows keep their place when the header changes its size. At
    // the very top the header stays in view instead, as it may only just have
    // been laid out.
    if (scroll > 0)
    {
        move_content(header_change);
    }
    else
    {
        update_content_extent();
    }
    update_visible();
    redraw();
}

int list_view_base::index_at(unit x, unit y) const
{
    const unit along = is_vertical() ? y : x;
    const unit across = is_vertical() ? x : y;
    const unit cross_size = is_vertical() ? *width : *height;
    if (along < 0 || across < 0 || across >= cross_size)
    {
        return -1;
    }
    const int index = rows_->row_at(along - header_.extent);
    return index >= 0 && along >= row_offset(index) + label_size_at(index) &&
                   along < row_offset(index) + rows_->size(index)
               ? index
               : -1;
}

void list_view_base::shift_current_index(int first, int count_changed,
                                         bool inserted)
{
    int index = *current_index;
    if (inserted && *count == count_changed)
    {
        // The first rows of an empty model: the first one becomes current
        // unless an index has been assigned.
        if (index < 0 && !current_index_assigned_)
        {
            move_current_index(0);
        }
        return;
    }
    if (index < 0)
    {
        return;
    }
    if (inserted)
    {
        if (first <= index)
        {
            index += count_changed;
        }
    }
    else if (first + count_changed <= index)
    {
        index -= count_changed;
    }
    else if (first <= index)
    {
        index = std::min(first, *count - 1);
    }
    if (index < 0)
    {
        current_index_assigned_ = false;
    }
    move_current_index(index);
}

void list_view_base::follow_current_row(int from, int to, int moved)
{
    if (has_current_row())
    {
        move_current_index(
            detail::moved_row_index(*current_index, from, to, moved));
    }
}

void list_view_base::move_current_index(int index)
{
    repairing_current_ = true;
    current_index.set_current_value(index);
    repairing_current_ = false;
}

bool list_view_base::has_current_row() const
{
    return *current_index >= 0 && *current_index < *count;
}

void list_view_base::select_first_row()
{
    const bool keep = !had_model_ && current_index_assigned_;
    had_model_ = true;
    if (!keep)
    {
        current_index_assigned_ = false;
        move_current_index(*count > 0 ? 0 : -1);
    }
}

void list_view_base::clamp_current_index()
{
    if (*current_index >= *count)
    {
        move_current_index(*count - 1);
    }
}

void list_view_base::refresh_current()
{
    current_item.set(has_current_row() ? instance_at(*current_index)
                                       : item_ptr{});
    place_highlight(true);
}

void list_view_base::reset_position()
{
    if (is_vertical())
    {
        content_y.set_current_value(0);
    }
    else
    {
        content_x.set_current_value(0);
    }
    reset_edge_ = target_edge(*current_index, contain);
    position_view_at_index(*current_index, contain);
}

void list_view_base::install_highlight(ptr<item> highlight)
{
    clear_highlight();
    auto tracked = retain_item(std::move(highlight));
    insert(tracked, 0);
    highlight_item.set(tracked);
    place_highlight(false);
}

void list_view_base::clear_highlight()
{
    if (highlight_motion_)
    {
        highlight_motion_->stop();
        highlight_motion_ = {};
    }
    if (auto previous = take_retained_item(*highlight_item))
    {
        detach_child(*highlight_item);
        if (highlight_item->get() == previous.get())
        {
            highlight_item.set(item_ptr{});
        }
    }
}

void list_view_base::place_highlight(bool animate)
{
    auto* highlight = highlight_item->get();
    if (!highlight)
    {
        return;
    }
    highlight->visible = has_current_row();
    if (!has_current_row() || !highlight_follows_current_item)
    {
        return;
    }
    const auto cell = cell_rectangle(*current_index);
    const bool vertical_view = is_vertical();
    auto& moving = vertical_view ? highlight->y : highlight->x;
    const unit destination = vertical_view ? cell.y : cell.x;
    if (vertical_view)
    {
        highlight->x = cell.x;
        highlight->width = cell.width;
        highlight->height = cell.height;
    }
    else
    {
        highlight->y = cell.y;
        highlight->height = cell.height;
        highlight->width = cell.width;
    }

    auto* owner = scene();
    const bool motion_allowed = animate && owner &&
                                owner->theme->animations_enabled &&
                                *highlight_move_duration != 0;
    if (highlight_motion_)
    {
        highlight_motion_->stop();
    }
    const unit distance = std::abs(destination - *moving);
    if (!motion_allowed || distance <= 0)
    {
        moving = destination;
        return;
    }
    int duration = *highlight_move_duration;
    if (duration < 0)
    {
        const unit velocity = std::max(unit{1}, *highlight_move_velocity);
        duration = static_cast<int>(std::ceil(distance / velocity * 1000));
    }
    if (!highlight_motion_)
    {
        highlight_motion_ =
            make_ptr<number_animation>(owner->runtime_service(), moving);
    }
    else
    {
        highlight_motion_->set_target(moving);
    }
    highlight_motion_->from = *moving;
    highlight_motion_->to = destination;
    highlight_motion_->duration = duration;
    highlight_motion_->start();
}

void list_view_base::describe_accessibility(
    accessible_description& description) const
{
    flickable::describe_accessibility(description);
    description.role = accessible_role::list;
}

} // namespace circle
