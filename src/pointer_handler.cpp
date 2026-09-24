#include <circle/pointer_handler.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>

#include <algorithm>

namespace circle {

namespace {

circle::point scene_position(const event& ev)
{
    switch (ev.sdl->type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        return {ev.sdl->motion.x, ev.sdl->motion.y};
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return {ev.sdl->button.x, ev.sdl->button.y};
    default:
        return {};
    }
}

mouse_buttons pressed_buttons(const event& ev)
{
    if (ev.sdl->type == SDL_EVENT_MOUSE_MOTION)
        return static_cast<mouse_buttons>(ev.sdl->motion.state);
    if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        return static_cast<mouse_buttons>(
            SDL_BUTTON_MASK(ev.sdl->button.button));
    return mouse_buttons::none;
}

} // namespace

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

handler_point pointer_handler::make_point(const event& ev) const
{
    return make_point(ev, scene_position(ev));
}

handler_point pointer_handler::make_point(
    const event& ev, circle::point scene_press) const
{
    handler_point result;
    result.scene_position = scene_position(ev);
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
    result.pressed_buttons = pressed_buttons(ev);
    result.modifiers = static_cast<key_modifiers>(SDL_GetModState());
    result.pressure =
        result.pressed_buttons != mouse_buttons::none ? 1.0f : 0.0f;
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
