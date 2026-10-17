#include <circle/pointer_handler.hpp>

#include <chrono>

#include <algorithm>

namespace circle {

bool handler_point::operator==(const handler_point& other) const
{
    return id == other.id && position == other.position &&
           press_position == other.press_position &&
           scene_grab_position == other.scene_grab_position &&
           scene_position == other.scene_position &&
           scene_press_position == other.scene_press_position &&
           velocity == other.velocity &&
           pressed_buttons == other.pressed_buttons &&
           modifiers == other.modifiers && pressure == other.pressure &&
           rotation == other.rotation;
}

pointer_handler::pointer_handler(item& parent_item)
    : parent_{item::tracking_from(&parent_item)}, target{parent_}
{
    parent_item.register_pointer_handler(this);
}

pointer_handler::~pointer_handler()
{
    if (parent_)
        parent_->unregister_pointer_handler(this);
}

bool pointer_handler::effectively_enabled() const
{
    if (!enabled || !parent_)
        return false;

    for (const item* current = parent_.get(); current;
         current = current->parent.get())
    {
        if (!current->enabled || !current->visible)
            return false;
    }
    return true;
}

bool pointer_handler::accepts_initial_point(float scene_x, float scene_y) const
{
    if (!effectively_enabled())
        return false;

    const auto [local_x, local_y] = parent_->map_to_local(scene_x, scene_y);
    const auto extra = std::max(unit{0}, *margin);
    return local_x >= -extra && local_y >= -extra &&
           local_x < *parent->width + extra &&
           local_y < *parent->height + extra;
}

std::uint64_t pointer_handler::event_time(std::uint64_t timestamp)
{
    if (timestamp != 0)
    {
        return timestamp;
    }
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
}

handler_point pointer_handler::make_point(const event& ev) const
{
    return make_point(ev, ev.pointer.position);
}

handler_point pointer_handler::make_point(
    const event& ev, circle::point scene_press) const
{
    handler_point result;
    result.id = static_cast<int>(ev.pointer.id);
    result.scene_position = ev.pointer.position;
    result.scene_press_position = scene_press;
    result.scene_grab_position = scene_press;

    if (parent_)
    {
        const auto local = parent_->map_to_local(result.scene_position.x,
                                                result.scene_position.y);
        result.position = {local.first, local.second};
        const auto local_press =
            parent_->map_to_local(scene_press.x, scene_press.y);
        result.press_position = {local_press.first, local_press.second};
    }
    result.pressed_buttons = ev.pointer.buttons;
    result.modifiers = ev.pointer.modifiers;
    result.pressure = ev.pointer.pressure;
    result.velocity = velocity_.velocity();
    return result;
}

pointer_handler::event_result pointer_handler::deliver(const event& ev)
{
    if (!effectively_enabled())
    {
        if (grab_state_ != grab_state::none)
            cancel_grab();
        return event_result::release;
    }

    const auto time = event_time(ev.pointer.timestamp);
    if (ev.pointer.type == pointer_event_type::press)
    {
        velocity_.reset(ev.pointer.position, time);
    }
    else
    {
        velocity_.add(ev.pointer.position, time);
    }
    last_point_ = make_point(ev);
    return handle_pointer_event(ev, last_point_);
}

void pointer_handler::set_grab(grab_state state)
{
    if (grab_state_ == state)
        return;
    if (grab_state_ != grab_state::none)
        release_grab();

    grab_state_ = state;
    active_ = state == grab_state::exclusive_grab;
    grab_changed(state == grab_state::exclusive_grab
                     ? grab_transition::grab_exclusive
                     : grab_transition::grab_passive,
                 last_point_);
}

void pointer_handler::release_grab()
{
    if (grab_state_ == grab_state::none)
        return;

    const auto transition =
        grab_state_ == grab_state::exclusive_grab
            ? grab_transition::ungrab_exclusive
            : grab_transition::ungrab_passive;
    grab_state_ = grab_state::none;
    active_ = false;
    grab_changed(transition, last_point_);
}

void pointer_handler::cancel_grab()
{
    if (grab_state_ == grab_state::none)
        return;

    const auto transition =
        grab_state_ == grab_state::exclusive_grab
            ? grab_transition::cancel_grab_exclusive
            : grab_transition::cancel_grab_passive;
    grab_state_ = grab_state::none;
    active_ = false;
    handle_grab_canceled(last_point_);
    canceled(last_point_);
    grab_changed(transition, last_point_);
}

} // namespace circle
