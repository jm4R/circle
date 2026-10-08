#pragma once

#include <circle/event.hpp>

#include <cstdint>

union SDL_Event;

namespace circle {

class scene;

namespace detail {
bool register_circle_events();
}

event to_circle_event(const SDL_Event& event,
                      size touch_extent = {1, 1});
SDL_Event to_sdl_event(const event& event) noexcept;

std::uint32_t sdl_input_window_id(const SDL_Event& event) noexcept;
// Returns true only when Circle consumes the translated input event.
bool send_sdl_input_event(scene& target, const SDL_Event& event);

} // namespace circle
