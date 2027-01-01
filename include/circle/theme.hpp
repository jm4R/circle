#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/geometry.hpp>

#include <string>

namespace circle {

struct theme
{
    color window_background;
    color surface;
    color surface_hovered;
    color surface_pressed;
    color border;
    color accent;
    color accent_hovered;
    color foreground_on_accent;
    color foreground;
    color foreground_muted;
    color foreground_disabled;
    color focus;
    color selection;
    color modal_scrim;

    unit control_height{36};
    unit small_control_height{24};
    unit horizontal_padding{12};
    unit item_spacing{8};
    unit corner_radius{6};
    unit border_width{1};
    unit indicator_size{18};
    unit slider_track_thickness{4};
    unit slider_thumb_size{18};
    unit popup_item_height{32};
    // Width of a menu, unless set on the menu itself.
    unit menu_width{200};
    // Font of the texts in controls and of Label, TextField and TextArea. An
    // empty family is the default font.
    int control_font_size{14};
    std::string control_font_family;
    font_weight control_font_weight{font_weight::normal};

    // Motion is part of the visual style, not the logical control state.
    // Set animations_enabled to false for a reduced-motion theme.
    bool animations_enabled{true};
    int short_animation_duration{100};
    int medium_animation_duration{180};
    int progress_animation_duration{1000};
};

CIRCLE_API bool operator==(const theme& lhs, const theme& rhs) noexcept;
inline bool operator!=(const theme& lhs, const theme& rhs) noexcept
{
    return !(lhs == rhs);
}

// Built-in themes are value factories. Copy one, customize it and assign it
// to window::theme.
CIRCLE_API theme light_theme();
CIRCLE_API theme dark_theme();

} // namespace circle
