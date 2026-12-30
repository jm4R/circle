#include <circle/accessibility.hpp>
#include <circle/list_view.hpp>

#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <algorithm>
#include <cmath>

namespace circle {

list_view_base::list_view_base()
{
    key_navigation_enabled = BIND_EQ(interactive);

    // Only the scrolling axis gets a content size; the other stays 0, so
    // flickable clamps it to no scrolling at all. flickable also clamps the
    // scroll position whenever these change, so resizing the model or
    // flipping the orientation keeps it in bounds for free.
    content_height = BIND((count, c), (cell_size, cs), (orientation, o),
                          o == list_view_base::vertical ? c * cs : unit{0});
    content_width = BIND((count, c), (cell_size, cs), (orientation, o),
                         o == list_view_base::horizontal ? c * cs : unit{0});

    auto on_change = [this] {
        update_visible();
        redraw();
    };
    content_x.value_changed().connect(on_change);
    content_y.value_changed().connect(on_change);
    width.value_changed().connect(on_change);
    height.value_changed().connect(on_change);
    cell_size.value_changed().connect(on_change);

    orientation.value_changed().connect([this] {
        reset_items();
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
    const unit offset = index * *cell_size;
    if (is_vertical())
    {
        return {0, offset, *width, *cell_size};
    }
    return {offset, 0, *cell_size, *height};
}

void list_view_base::position_view_at_index(int index, position_mode_t mode)
{
    if (index < 0 || index >= *count)
    {
        return;
    }
    const bool vertical_view = is_vertical();
    const unit viewport = vertical_view ? *height : *width;
    const unit scroll = vertical_view ? *content_y : *content_x;
    const unit start = index * *cell_size;
    const unit finish = start + *cell_size;
    unit target = scroll;
    switch (mode)
    {
    case beginning:
        target = start;
        break;
    case center:
        target = start - (viewport - *cell_size) / 2;
        break;
    case end:
        target = finish - viewport;
        break;
    case ensure_visible:
        if (finish > scroll && start < scroll + viewport)
        {
            return;
        }
        [[fallthrough]];
    case contain:
        if (viewport <= 0 || start < scroll ||
            (mode == contain && *cell_size > viewport))
        {
            target = start;
        }
        else if (finish > scroll + viewport)
        {
            target = finish - viewport;
        }
        break;
    }
    const unit total = vertical_view ? *content_height : *content_width;
    target = std::clamp(target, unit{0}, std::max(unit{0}, total - viewport));
    if (vertical_view)
    {
        content_y.set_current_value(target);
    }
    else
    {
        content_x.set_current_value(target);
    }
}

void list_view_base::position_view_at_beginning()
{
    position_view_at_index(0, beginning);
}

void list_view_base::position_view_at_end()
{
    position_view_at_index(*count - 1, end);
}

int list_view_base::index_at(unit x, unit y) const
{
    if (*cell_size <= 0)
    {
        return -1;
    }
    const unit along = is_vertical() ? y : x;
    const unit across = is_vertical() ? x : y;
    const unit cross_size = is_vertical() ? *width : *height;
    if (along < 0 || across < 0 || across >= cross_size)
    {
        return -1;
    }
    const int index = static_cast<int>(std::floor(along / *cell_size));
    return index < *count ? index : -1;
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
