#pragma once

#include <circle/geometry.hpp>

#include <SDL3/SDL_video.h>

#include <functional>

struct SDL_Window;
namespace circle::detail {
bool start_system_move(SDL_Window* window);

inline SDL_HitTestResult
    system_move_hit_test(const std::function<bool(point)>& hit_test,
                         const SDL_Point& position) noexcept
{
    try
    {
        if (hit_test && hit_test({unit(position.x), unit(position.y)}))
        {
            return SDL_HITTEST_DRAGGABLE;
        }
    }
    catch (...)
    {
        // Exceptions must not cross SDL's C callback boundary.
    }
    return SDL_HITTEST_NORMAL;
}
} // namespace circle::detail
