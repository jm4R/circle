#include <circle/event.hpp>
#include <private/gfx.hpp>

#include <SDL3/SDL_keyboard.h>

namespace circle {

constexpr static Uint32 INVALID_EVENT = 0xffffffff;
static Uint32 SDL_CIRCLE_EVENT = INVALID_EVENT;

bool detail::register_circle_events()
{
    SDL_CIRCLE_EVENT = SDL_RegisterEvents(1);
    return SDL_CIRCLE_EVENT != INVALID_EVENT;
}

event to_circle_event(const gfx::event& ev) noexcept
{
    if (ev.type == SDL_CIRCLE_EVENT)
    {
        event res{};
        res.type = static_cast<event_type>(ev.user.code);
        switch (res.type)
        {
        case event_type::sdl:
            res.sdl = &ev;
            break;
        case event_type::timer:
            res.timer =
                timer_event{static_cast<gfx::timer_id>(ev.user.reserved)};
            break;
        case event_type::user:
            res.user_data = user_event{ev.user.data1, ev.user.data2};
            break;
        }
        return res;
    }

    return event{event_type::sdl, &ev};
}

gfx::event to_sdl_event(const event& ev) noexcept
{
    gfx::event res{};
    res.type = SDL_CIRCLE_EVENT;
    res.user = SDL_UserEvent{
        SDL_CIRCLE_EVENT, 0,      0, 0, static_cast<Sint32>(ev.type),
        nullptr,          nullptr};
    switch (ev.type)
    {
    case event_type::sdl:
        break;
    case event_type::timer:
        static_assert(sizeof(res.user.code) == sizeof(Sint32));
        res.user.reserved = static_cast<Sint32>(ev.timer.id);
        break;
    case event_type::user:
        res.user.data1 = ev.user_data.data1;
        res.user.data2 = ev.user_data.data2;
        break;
    }

    return res;
}

std::string key_name(key_code key)
{
    return SDL_GetKeyName(static_cast<SDL_Keycode>(key));
}

} // namespace circle
