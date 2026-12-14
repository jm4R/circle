#include <circle/screen.hpp>

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <limits>

namespace circle {
namespace {

screen::orientation_t to_orientation(SDL_DisplayOrientation value)
{
    switch (value)
    {
    case SDL_ORIENTATION_LANDSCAPE:
        return screen::orientation_t::landscape_orientation;
    case SDL_ORIENTATION_LANDSCAPE_FLIPPED:
        return screen::orientation_t::inverted_landscape_orientation;
    case SDL_ORIENTATION_PORTRAIT:
        return screen::orientation_t::portrait_orientation;
    case SDL_ORIENTATION_PORTRAIT_FLIPPED:
        return screen::orientation_t::inverted_portrait_orientation;
    case SDL_ORIENTATION_UNKNOWN:
        return screen::orientation_t::primary_orientation;
    }
    return screen::orientation_t::primary_orientation;
}

} // namespace

void screen::refresh(SDL_Window* window)
{
    SDL_DisplayID display = SDL_GetDisplayForWindow(window);
    if (!display)
    {
        display = SDL_GetPrimaryDisplay();
    }

    SDL_Rect bounds{};
    if (display && SDL_GetDisplayBounds(display, &bounds))
    {
        width.set(bounds.w);
        height.set(bounds.h);
    }

    SDL_Rect usable{};
    if (display && SDL_GetDisplayUsableBounds(display, &usable))
    {
        desktop_available_width.set(usable.w);
        desktop_available_height.set(usable.h);
    }

    int count{};
    SDL_DisplayID* displays = SDL_GetDisplays(&count);
    if (displays && count > 0)
    {
        int left = std::numeric_limits<int>::max();
        int top = std::numeric_limits<int>::max();
        int right = std::numeric_limits<int>::min();
        int bottom = std::numeric_limits<int>::min();
        bool found{};
        for (int index = 0; index < count; ++index)
        {
            SDL_Rect value{};
            if (!SDL_GetDisplayBounds(displays[index], &value))
            {
                continue;
            }
            found = true;
            left = std::min(left, value.x);
            top = std::min(top, value.y);
            right = std::max(right, value.x + value.w);
            bottom = std::max(bottom, value.y + value.h);
        }
        if (found)
        {
            virtual_x.set(left);
            virtual_y.set(top);
            virtual_width.set(right - left);
            virtual_height.set(bottom - top);
        }
    }
    SDL_free(displays);

    const char* display_name = display ? SDL_GetDisplayName(display) : nullptr;
    name.set(display_name ? display_name : "");

    const float scale = std::max(0.0f, SDL_GetWindowDisplayScale(window));
    device_pixel_ratio.set(scale > 0.0f ? scale : 1.0f);
    constexpr float logical_dpi = 96.0f;
    constexpr float millimeters_per_inch = 25.4f;
    logical_pixel_density.set(logical_dpi * *device_pixel_ratio /
                              millimeters_per_inch);
    pixel_density.set(*logical_pixel_density);

    if (display)
    {
        primary_orientation.set(
            to_orientation(SDL_GetNaturalDisplayOrientation(display)));
        orientation.set(
            to_orientation(SDL_GetCurrentDisplayOrientation(display)));
    }
}

} // namespace circle
