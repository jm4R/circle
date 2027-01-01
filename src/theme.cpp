#include <circle/theme.hpp>

#include <tuple>

namespace circle {

namespace {

auto values(const theme& value)
{
    return std::tie(
        value.window_background, value.surface, value.surface_hovered,
        value.surface_pressed, value.border, value.accent,
        value.accent_hovered, value.foreground_on_accent, value.foreground,
        value.foreground_muted,
        value.foreground_disabled, value.focus, value.selection,
        value.modal_scrim,
        value.control_height, value.small_control_height,
        value.horizontal_padding, value.item_spacing, value.corner_radius,
        value.border_width, value.indicator_size,
        value.slider_track_thickness, value.slider_thumb_size,
        value.popup_item_height, value.menu_width, value.control_font_size,
        value.control_font_family, value.control_font_weight,
        value.animations_enabled, value.short_animation_duration,
        value.medium_animation_duration,
        value.progress_animation_duration);
}

} // namespace

bool operator==(const theme& lhs, const theme& rhs) noexcept
{
    return values(lhs) == values(rhs);
}

theme light_theme()
{
    theme result;
    result.window_background = 0xf5f6f8;
    result.surface = 0xffffff;
    result.surface_hovered = 0xf0f3f8;
    result.surface_pressed = 0xe3e8f0;
    result.border = 0xb7c0cc;
    result.accent = 0x1769e0;
    result.accent_hovered = 0x0b57c4;
    result.foreground_on_accent = 0xffffff;
    result.foreground = 0x20242a;
    result.foreground_muted = 0x667080;
    result.foreground_disabled = 0x9aa2ad;
    result.focus = 0x4c8dff;
    result.selection = argb(0x502f7de1);
    result.modal_scrim = argb(0x52000000);
    return result;
}

theme dark_theme()
{
    theme result;
    result.window_background = 0x17191d;
    result.surface = 0x252930;
    result.surface_hovered = 0x303640;
    result.surface_pressed = 0x1e2228;
    result.border = 0x4b5360;
    result.accent = 0x5b9cff;
    result.accent_hovered = 0x78adff;
    result.foreground_on_accent = 0x101318;
    result.foreground = 0xf2f4f7;
    result.foreground_muted = 0xaeb6c2;
    result.foreground_disabled = 0x737b87;
    result.focus = 0x82b5ff;
    result.selection = argb(0x704c8dff);
    result.modal_scrim = argb(0x70000000);
    return result;
}

} // namespace circle
