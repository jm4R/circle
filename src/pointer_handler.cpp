#include <circle/pointer_handler.hpp>

#include <chrono>

#include <algorithm>
#include <utility>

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
    {
        parent_->unregister_pointer_handler(this);
    }
}

bool pointer_handler::effectively_enabled() const
{
    if (!enabled || !parent_)
    {
        return false;
    }

    for (const item* current = parent_.get(); current;
         current = current->parent().get())
    {
        if (!current->enabled || !current->visible)
        {
            return false;
        }
    }
    return true;
}

bool pointer_handler::accepts_initial_point(float scene_x, float scene_y) const
{
    return effectively_enabled() && parent_contains({scene_x, scene_y});
}

bool pointer_handler::parent_contains(circle::point scene_position) const
{
    if (!parent_)
    {
        return false;
    }

    const auto [local_x, local_y] =
        parent_->map_to_local(scene_position.x, scene_position.y);
    const auto extra = std::max(unit{0}, *margin);
    return local_x >= -extra && local_y >= -extra &&
           local_x < *parent_->width + extra &&
           local_y < *parent_->height + extra;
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
    return make_point(ev, ev.pointer.type == pointer_event_type::press
                              ? ev.pointer.position
                              : last_point_.scene_press_position);
}

handler_point pointer_handler::make_point(const event& ev,
                                          circle::point scene_press) const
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
        if (ev.pointer.type == pointer_event_type::press)
        {
            const auto local_press =
                parent_->map_to_local(scene_press.x, scene_press.y);
            result.press_position = {local_press.first, local_press.second};
        }
        else
        {
            result.press_position = last_point_.press_position;
        }
    }
    result.pressed_buttons = ev.pointer.buttons;
    result.modifiers = ev.pointer.modifiers;
    result.pressure = ev.pointer.pressure;
    result.velocity = velocity_.velocity();
    return result;
}

pointer_handler::event_result pointer_handler::deliver(const event& ev)
{
    if (!enabled && grab_state_ != grab_state::none)
    {
        if (ev.pointer.type == pointer_event_type::release)
        {
            last_point_ = make_point(ev);
            handle_grab_canceled(last_point_);
            return event_result::release;
        }
        return event_result::ignore;
    }
    if (!effectively_enabled())
    {
        if (grab_state_ != grab_state::none)
        {
            cancel_grab();
        }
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
    {
        return;
    }
    auto self = tracking_from(this);
    if (grab_state_ == grab_state::passive &&
        state == grab_state::exclusive_grab)
    {
        retained_passive_ = true;
    }
    else
    {
        if (grab_state_ != grab_state::none)
        {
            const auto previous = grab_generation_;
            release_grab();
            if (!self || grab_generation_ != previous + 1)
            {
                return;
            }
        }
        retained_passive_ = false;
    }
    const auto generation = ++grab_generation_;
    const auto point = last_point_;
    grab_state_ = state;
    active.set(state == grab_state::exclusive_grab);
    if (!self || grab_generation_ != generation)
    {
        return;
    }
    grab_changed(state == grab_state::exclusive_grab
                     ? grab_transition::grab_exclusive
                     : grab_transition::grab_passive,
                 point);
}

void pointer_handler::release_grab()
{
    if (grab_state_ == grab_state::none)
    {
        return;
    }
    auto self = tracking_from(this);
    const auto generation = ++grab_generation_;
    const auto transition = grab_state_ == grab_state::exclusive_grab
                                ? grab_transition::ungrab_exclusive
                                : grab_transition::ungrab_passive;
    const bool also_passive = std::exchange(retained_passive_, false);
    const auto point = last_point_;
    grab_state_ = grab_state::none;
    active.set(false);
    if (!self || grab_generation_ != generation)
    {
        return;
    }
    grab_changed(transition, point);
    if (self && grab_generation_ == generation && also_passive)
    {
        grab_changed(grab_transition::ungrab_passive, point);
    }
}

void pointer_handler::cancel_grab()
{
    if (grab_state_ == grab_state::none)
    {
        return;
    }
    auto self = tracking_from(this);
    const auto generation = ++grab_generation_;
    const bool exclusive = grab_state_ == grab_state::exclusive_grab;
    const auto transition = exclusive ? grab_transition::cancel_grab_exclusive
                                      : grab_transition::cancel_grab_passive;
    const bool also_passive = std::exchange(retained_passive_, false);
    const auto point = last_point_;
    grab_state_ = grab_state::none;
    active.set(false);
    if (!self || grab_generation_ != generation)
    {
        return;
    }
    handle_grab_canceled(point);
    if (!self || grab_generation_ != generation)
    {
        return;
    }
    // Each held grab publishes cancellation before its release notification.
    for (int i = 0; i < (also_passive ? 2 : 1); ++i)
    {
        canceled(point);
        if (!self || grab_generation_ != generation)
        {
            return;
        }
        grab_changed(transition, point);
        if (!self || grab_generation_ != generation)
        {
            return;
        }
    }
    grab_changed(exclusive ? grab_transition::ungrab_exclusive
                           : grab_transition::ungrab_passive,
                 point);
    if (self && grab_generation_ == generation && also_passive)
    {
        grab_changed(grab_transition::ungrab_passive, point);
    }
}

} // namespace circle
