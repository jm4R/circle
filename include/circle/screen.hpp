#pragma once

#include <circle/export.hpp>

#include <circle/reactive/property.hpp>

#include <string>

struct SDL_Window;

namespace circle {

class CIRCLE_API screen
{
public:
    enum class orientation_t
    {
        primary_orientation,
        portrait_orientation,
        landscape_orientation,
        inverted_portrait_orientation,
        inverted_landscape_orientation
    };

public: /*read-only properties*/
    readonly_property<int, screen> width;
    readonly_property<int, screen> height;
    readonly_property<int, screen> desktop_available_width;
    readonly_property<int, screen> desktop_available_height;
    readonly_property<int, screen> virtual_x;
    readonly_property<int, screen> virtual_y;
    readonly_property<int, screen> virtual_width;
    readonly_property<int, screen> virtual_height;
    readonly_property<float, screen> pixel_density;
    readonly_property<float, screen> logical_pixel_density;
    readonly_property<float, screen> device_pixel_ratio{1.0f};
    readonly_property<std::string, screen> name;
    readonly_property<std::string, screen> manufacturer;
    readonly_property<std::string, screen> model;
    readonly_property<std::string, screen> serial_number;
    readonly_property<orientation_t, screen> orientation{
        orientation_t::primary_orientation};
    readonly_property<orientation_t, screen> primary_orientation{
        orientation_t::primary_orientation};

public:
    screen(const screen&) = delete;
    screen& operator=(const screen&) = delete;
    screen(screen&&) = delete;
    screen& operator=(screen&&) = delete;

private:
    screen() = default;
    void refresh(SDL_Window* window);

    friend class window;
};

} // namespace circle
