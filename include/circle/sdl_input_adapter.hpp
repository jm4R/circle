#pragma once

#include <circle/export.hpp>

#include <circle/event.hpp>

#include <cstdint>

union SDL_Event;

namespace circle {

class scene;

namespace detail {
bool register_circle_events();
}

// Stateless snapshot conversion; use send_sdl_input_event for ordered button
// masks across a stream of queued SDL events.
CIRCLE_API event to_circle_event(const SDL_Event& event,
                                 size touch_extent = {1, 1});
CIRCLE_API SDL_Event to_sdl_event(const event& event) noexcept;

CIRCLE_API std::uint32_t sdl_input_window_id(const SDL_Event& event) noexcept;
// Returns true only when Circle consumes the translated input event.
CIRCLE_API bool send_sdl_input_event(scene& target, const SDL_Event& event);

} // namespace circle
