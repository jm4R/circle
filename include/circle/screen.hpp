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

private:
    property<int> width_;
    property<int> height_;
    property<int> desktop_available_width_;
    property<int> desktop_available_height_;
    property<int> virtual_x_;
    property<int> virtual_y_;
    property<int> virtual_width_;
    property<int> virtual_height_;
    property<float> pixel_density_;
    property<float> logical_pixel_density_;
    property<float> device_pixel_ratio_{1.0f};
    property<std::string> name_;
    property<std::string> manufacturer_;
    property<std::string> model_;
    property<std::string> serial_number_;
    property<orientation_t> orientation_{orientation_t::primary_orientation};
    property<orientation_t> primary_orientation_{
        orientation_t::primary_orientation};

public: /*read-only properties*/
    const read_only_property<int> width{width_};
    const read_only_property<int> height{height_};
    const read_only_property<int> desktop_available_width{
        desktop_available_width_};
    const read_only_property<int> desktop_available_height{
        desktop_available_height_};
    const read_only_property<int> virtual_x{virtual_x_};
    const read_only_property<int> virtual_y{virtual_y_};
    const read_only_property<int> virtual_width{virtual_width_};
    const read_only_property<int> virtual_height{virtual_height_};
    const read_only_property<float> pixel_density{pixel_density_};
    const read_only_property<float> logical_pixel_density{
        logical_pixel_density_};
    const read_only_property<float> device_pixel_ratio{device_pixel_ratio_};
    const read_only_property<std::string> name{name_};
    const read_only_property<std::string> manufacturer{manufacturer_};
    const read_only_property<std::string> model{model_};
    const read_only_property<std::string> serial_number{serial_number_};
    const read_only_property<orientation_t> orientation{orientation_};
    const read_only_property<orientation_t> primary_orientation{
        primary_orientation_};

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
