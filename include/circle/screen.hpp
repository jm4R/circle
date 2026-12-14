#pragma once

#include <circle/read_only_property.hpp>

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
    read_only_property<int, screen> width;
    read_only_property<int, screen> height;
    read_only_property<int, screen> desktop_available_width;
    read_only_property<int, screen> desktop_available_height;
    read_only_property<int, screen> virtual_x;
    read_only_property<int, screen> virtual_y;
    read_only_property<int, screen> virtual_width;
    read_only_property<int, screen> virtual_height;
    read_only_property<float, screen> pixel_density;
    read_only_property<float, screen> logical_pixel_density;
    read_only_property<float, screen> device_pixel_ratio{1.0f};
    read_only_property<std::string, screen> name;
    read_only_property<std::string, screen> manufacturer;
    read_only_property<std::string, screen> model;
    read_only_property<std::string, screen> serial_number;
    read_only_property<orientation_t, screen> orientation{
        orientation_t::primary_orientation};
    read_only_property<orientation_t, screen> primary_orientation{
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
