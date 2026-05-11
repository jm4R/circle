#pragma once

#include <circle/utils/gfx.hpp>

#include <cstdint>

namespace circle {

namespace detail {
bool register_circle_events();
}

enum class event_type : std::uint32_t
{
    sdl,
    timer,
    render,
    user = 1000
};

struct timer_event
{
    gfx::timer_id id;
};

struct user_event
{
    void* data1;
    void* data2;
};

struct event
{
    event_type type;
    union
    {
        const gfx::event* sdl;
        timer_event timer;
        user_event user_data;
    };
};

event to_circle_event(const gfx::event& ev) noexcept;
gfx::event to_sdl_event(const event& ev) noexcept;

} // namespace circle