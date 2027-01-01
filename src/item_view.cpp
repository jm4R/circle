#include <circle/accessibility.hpp>
#include <circle/item_view.hpp>

#include "private/accessible_delegate.hpp"

#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/row_extents.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace circle {

item_view_base::item_view_base()
    : rows_{std::make_unique<detail::row_extents>()}
{
    key_navigation_enabled = BIND_EQ(interactive);

    // Only the scrolling axis gets a content size; the other stays 0, so
    // flickable clamps it to no scrolling at all. flickable also clamps the
    // scroll position whenever these change, so resizing the model or
    // flipping the orientation keeps it in bounds for free.
    content_height = BIND((content_extent_, extent),
                          (scrolls_vertically_, down), down ? extent : unit{0});
    content_width = BIND((content_extent_, extent), (scrolls_vertically_, down),
                         down ? unit{0} : extent);

    auto on_change = [this] { refresh(); };
    content_x.value_changed().connect(on_change);
    content_y.value_changed().connect(on_change);
    width.value_changed().connect(on_change);
    height.value_changed().connect(on_change);
    current_index.value_changed() += [this] { request_semantic_update(); };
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
        const int before = *current_index;
        if (!navigate(ev.key))
        {
            return;
        }
        ev.accepted = *current_index != before;
    });
}

item_view_base::~item_view_base() = default;

void item_view_base::refresh()
{
    update_lanes();
    update_edges();
    update_visible();
    redraw();
}

void item_view_base::set_vertical(bool value)
{
    if (value == is_vertical())
    {
        return;
    }
    scrolls_vertically_ = value;
    reset_items();
    update_lanes();
    update_edges();
    update_content_extent();
    update_visible();
    redraw();
}

void item_view_base::step_to(int index, int wrapped)
{
    if (*count == 0)
    {
        return;
    }
    if (index >= 0 && index < *count)
    {
        current_index.set_current_value(index);
    }
    else if (key_navigation_wraps)
    {
        current_index.set_current_value(wrapped);
    }
}

int item_view_base::line_count() const
{
    return (*count + lanes_ - 1) / lanes_;
}

void item_view_base::set_lanes(int value, unit lane_size)
{
    value = std::max(1, value);
    lane_size_ = lane_size;
    if (value != lanes_)
    {
        lanes_ = value;
        rows_->reset(line_count());
        update_content_extent();
    }
}

unit item_view_base::across(int index) const
{
    if (lane_size_ > 0)
    {
        return static_cast<unit>(index % lanes_) * lane_size_;
    }
    return is_vertical() ? *width : *height;
}

void item_view_base::place_across(item& delegate, int index) const
{
    if (lane_size_ > 0)
    {
        (is_vertical() ? delegate.x : delegate.y) = across(index);
    }
    else
    {
        (is_vertical() ? delegate.width : delegate.height) = across(index);
    }
}

void item_view_base::set_fixed_row_size(unit size)
{
    rows_->set_fixed_size(size);
    update_content_extent();
}

void item_view_base::set_row_spacing(unit value)
{
    const int first = first_visible_row();
    const unit before = row_offset(first);
    rows_->set_spacing(value);
    settle_rows(first, before);
}

rect item_view_base::cell_rectangle(int index) const
{
    const unit label = label_size_at(index);
    const unit offset = row_offset(index) + label;
    const unit extent = static_cast<unit>(rows_->size(index / lanes_)) - label;
    const unit side = lane_size_ > 0 ? across(index) : unit{0};
    const unit side_size = lane_size_ > 0 ? lane_size_ : across(index);
    if (is_vertical())
    {
        return {side, offset, side_size, extent};
    }
    return {offset, side, extent, side_size};
}

void item_view_base::position_view_at_index(int index, position_mode_t mode)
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

std::optional<item_view_base::position_mode_t>
    item_view_base::target_edge(int index, position_mode_t mode) const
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
    const unit extent = static_cast<unit>(rows_->size(index / lanes_)) +
                        covered_at_start(index);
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

unit item_view_base::position_for(int index, position_mode_t edge) const
{
    const unit viewport = is_vertical() ? *height : *width;
    const unit extent = static_cast<unit>(rows_->size(index / lanes_));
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

bool item_view_base::measures_rows() const
{
    return !rows_->is_fixed();
}

unit item_view_base::row_offset(int index) const
{
    return header_.extent + static_cast<unit>(rows_->offset(index / lanes_));
}

int item_view_base::first_visible_row() const
{
    const unit scroll =
        (is_vertical() ? *content_y : *content_x) - header_.extent;
    int line = rows_->row_at(scroll);
    // Only the spacing after this line is left in view.
    if (line >= 0 && line + 1 < rows_->count() && rows_->spacing() > 0 &&
        rows_->offset(line) + rows_->size(line) <= scroll)
    {
        ++line;
    }
    return line < 0 ? -1 : line * lanes_;
}

bool item_view_base::starts_in_view(int index) const
{
    const unit end = is_vertical() ? *content_y + *height : *content_x + *width;
    return measures_rows() ? row_offset(index) < end : row_offset(index) <= end;
}

void item_view_base::polish_delegate(item& delegate)
{
    delegate.polish_now();
}

void item_view_base::measure_row(int index, unit size)
{
    rows_->measure(index, size);
}

void item_view_base::reset_rows(int size)
{
    count.set(size);
    rows_->reset(line_count());
    update_content_extent();
}

unit item_view_base::insert_rows(int first, int added)
{
    if (lanes_ > 1)
    {
        reset_rows(*count + added);
        return 0;
    }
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

unit item_view_base::remove_rows(int first, int removed)
{
    if (lanes_ > 1)
    {
        reset_rows(*count - removed);
        return 0;
    }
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

unit item_view_base::move_rows(int from, int to, int moved)
{
    if (lanes_ > 1)
    {
        return 0;
    }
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

unit item_view_base::settle_rows(int anchor, unit offset)
{
    if (measures_rows() && rows_->all_measured_before(std::max(anchor, 0)))
    {
        rows_->update_estimate();
    }
    return anchor < 0 ? unit{0} : move_content(row_offset(anchor) - offset);
}

unit item_view_base::move_content(unit delta)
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

void item_view_base::update_content_extent()
{
    const unit rows_end = header_.extent + static_cast<unit>(rows_->total());
    content_extent_ = rows_end + footer_.extent;
    if (auto* footer = footer_item->get())
    {
        (is_vertical() ? footer->y : footer->x) = rows_end;
    }
}

bool item_view_base::correct_position()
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

void item_view_base::position_view_at_beginning()
{
    // Measuring rows on the way can move the position.
    constexpr int maximum_passes = 10;
    auto& position = is_vertical() ? content_y : content_x;
    for (int pass = 0; pass < maximum_passes && *position != 0; ++pass)
    {
        position.set_current_value(0);
    }
}

void item_view_base::position_view_at_end()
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

void item_view_base::install_edge(
    edge_item& edge, readonly_property<item_ptr, item_view_base>& shown,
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

void item_view_base::update_edges()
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

int item_view_base::index_at(unit x, unit y) const
{
    const unit along = (is_vertical() ? y : x) - header_.extent;
    const unit aside = is_vertical() ? x : y;
    const unit view_size = is_vertical() ? *width : *height;
    const unit lines_width =
        lane_size_ > 0 ? lane_size_ * static_cast<unit>(lanes_) : view_size;
    const int line = rows_->row_at(along);
    if (line < 0 || along < 0 || aside < 0 || aside >= lines_width)
    {
        return -1;
    }
    const int lane =
        lane_size_ > 0
            ? std::min(lanes_ - 1, static_cast<int>(aside / lane_size_))
            : 0;
    const int index = line * lanes_ + lane;
    const unit start =
        static_cast<unit>(rows_->offset(line)) + label_size_at(index);
    const unit finish =
        static_cast<unit>(rows_->offset(line) + rows_->size(line));
    return index < *count && along >= start && along < finish ? index : -1;
}

void item_view_base::shift_current_index(int first, int count_changed,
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

void item_view_base::follow_current_row(int from, int to, int moved)
{
    if (has_current_row())
    {
        move_current_index(
            detail::moved_row_index(*current_index, from, to, moved));
    }
}

void item_view_base::move_current_index(int index)
{
    repairing_current_ = true;
    current_index.set_current_value(index);
    repairing_current_ = false;
}

bool item_view_base::has_current_row() const
{
    return *current_index >= 0 && *current_index < *count;
}

void item_view_base::select_first_row()
{
    const bool keep = !had_model_ && current_index_assigned_;
    had_model_ = true;
    if (!keep)
    {
        current_index_assigned_ = false;
        move_current_index(*count > 0 ? 0 : -1);
    }
}

void item_view_base::clamp_current_index()
{
    if (*current_index >= *count)
    {
        move_current_index(*count - 1);
    }
}

void item_view_base::refresh_current()
{
    current_item.set(has_current_row() ? instance_at(*current_index)
                                       : item_ptr{});
    place_highlight(true);
}

void item_view_base::reset_position()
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

void item_view_base::install_highlight(ptr<item> highlight)
{
    clear_highlight();
    auto tracked = retain_item(std::move(highlight));
    insert(tracked, 0);
    highlight_item.set(tracked);
    place_highlight(false);
}

void item_view_base::clear_highlight()
{
    for (auto* motion : {&highlight_motion_, &highlight_across_motion_})
    {
        if (*motion)
        {
            (*motion)->stop();
            *motion = {};
        }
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

void item_view_base::place_highlight(bool animate)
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
    highlight->width = cell.width;
    highlight->height = cell.height;
    auto& along = is_vertical() ? highlight->y : highlight->x;
    auto& aside = is_vertical() ? highlight->x : highlight->y;
    move_highlight(highlight_motion_, along, is_vertical() ? cell.y : cell.x,
                   animate);
    move_highlight(highlight_across_motion_, aside,
                   is_vertical() ? cell.x : cell.y, animate);
}

void item_view_base::move_highlight(ptr<number_animation>& motion,
                                    property<unit>& moving, unit destination,
                                    bool animate)
{
    auto* owner = scene();
    const bool motion_allowed = animate && owner &&
                                owner->theme->animations_enabled &&
                                *highlight_move_duration != 0;
    if (motion)
    {
        motion->stop();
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
    if (!motion)
    {
        motion = make_ptr<number_animation>(owner->runtime_service(), moving);
    }
    else
    {
        motion->set_target(moving);
    }
    motion->from = *moving;
    motion->to = destination;
    motion->duration = duration;
    motion->start();
}

void item_view_base::describe_accessibility(
    accessible_description& description) const
{
    flickable::describe_accessibility(description);
    description.role = accessible_role::list;
    description.row_count = *count;
}

void item_view_base::collect_accessible_children(
    std::vector<accessible_node>& nodes) const
{
    std::vector<const item*> rows;
    std::vector<accessible_node> found;
    for (int index = std::max(0, first_visible_row()); index < *count; ++index)
    {
        const auto instance = instance_at(index);
        if (!instance)
        {
            break;
        }
        auto row =
            detail::describe_delegate(*instance, accessible_role::list_item);
        row.row = index;
        row.actions |= accessible_action::press;
        if (index == *current_index)
        {
            row.states |= accessible_state::current;
            if (active_focus)
            {
                row.states |= accessible_state::focused;
            }
        }
        rows.push_back(instance.get());
        found.push_back(std::move(row));
    }
    for (const auto& child : children())
    {
        if (child && std::ranges::find(rows, child.get()) == rows.end())
        {
            collect_accessible(*child, found);
        }
    }
    // Labels, the header and the footer are children after the rows.
    const bool vertical = is_vertical();
    std::ranges::stable_sort(found, [vertical](const auto& a, const auto& b) {
        const auto start = [vertical](const accessible_node& node) {
            return vertical ? std::pair{node.bounds.y, node.bounds.x}
                            : std::pair{node.bounds.x, node.bounds.y};
        };
        return start(a) < start(b);
    });
    std::ranges::move(found, std::back_inserter(nodes));
}

bool item_view_base::perform_child_accessibility_action(
    item& child, accessible_action action)
{
    if (action != accessible_action::press)
    {
        return false;
    }
    for (int index = std::max(0, first_visible_row()); index < *count; ++index)
    {
        const auto instance = instance_at(index);
        if (!instance)
        {
            return false;
        }
        if (instance.get() == &child)
        {
            current_index.set_current_value(index);
            return true;
        }
    }
    return false;
}

} // namespace circle
