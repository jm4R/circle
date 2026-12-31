#pragma once

#include <circle/event.hpp>

#include <string_view>

namespace circle::detail {

struct key_name_entry
{
    key_code key;
    std::string_view name;
    std::string_view alias;
};

// Keys whose printable name is not their own character. Shortcut parsing
// matches names and aliases case-insensitively.
inline constexpr key_name_entry named_keys[] = {
    {key_code::backspace, "Backspace", {}},
    {key_code::tab, "Tab", {}},
    {key_code::return_key, "Return", "Enter"},
    {key_code::escape, "Escape", "Esc"},
    {key_code::space, "Space", {}},
    {key_code::delete_key, "Delete", "Del"},
    {key_code::home, "Home", {}},
    {key_code::end, "End", {}},
    {key_code::page_up, "PgUp", "Page Up"},
    {key_code::page_down, "PgDown", "Page Down"},
    {key_code::right, "Right", {}},
    {key_code::left, "Left", {}},
    {key_code::down, "Down", {}},
    {key_code::up, "Up", {}},
    {key_code::keypad_enter, "Keypad Enter", {}},
    {key_code::return2, "Return 2", {}},
    {key_code::f1, "F1", {}},
    {key_code::f2, "F2", {}},
    {key_code::f3, "F3", {}},
    {key_code::f4, "F4", {}},
    {key_code::f5, "F5", {}},
    {key_code::f6, "F6", {}},
    {key_code::f7, "F7", {}},
    {key_code::f8, "F8", {}},
    {key_code::f9, "F9", {}},
    {key_code::f10, "F10", {}},
    {key_code::f11, "F11", {}},
    {key_code::f12, "F12", {}},
    {key_code::menu, "Menu", {}},
    {key_code::insert, "Insert", "Ins"},
    {key_code::f13, "F13", {}},
    {key_code::f14, "F14", {}},
    {key_code::f15, "F15", {}},
    {key_code::f16, "F16", {}},
    {key_code::f17, "F17", {}},
    {key_code::f18, "F18", {}},
    {key_code::f19, "F19", {}},
    {key_code::f20, "F20", {}},
    {key_code::f21, "F21", {}},
    {key_code::f22, "F22", {}},
    {key_code::f23, "F23", {}},
    {key_code::f24, "F24", {}},
    {key_code::caps_lock, "CapsLock", {}},
    {key_code::num_lock, "NumLock", {}},
    {key_code::scroll_lock, "ScrollLock", {}},
    {key_code::pause, "Pause", {}},
    {key_code::print, "Print", {}},
    {key_code::help, "Help", {}},
    {key_code::clear, "Clear", {}},
    {key_code::back, "Back", {}},
    {key_code::forward, "Forward", {}},
    {key_code::volume_up, "Volume Up", {}},
    {key_code::volume_down, "Volume Down", {}},
    {key_code::volume_mute, "Volume Mute", {}},
    {key_code::media_play, "Media Play", {}},
    {key_code::media_pause, "Media Pause", {}},
    {key_code::media_next, "Media Next", {}},
    {key_code::media_previous, "Media Previous", {}},
    {key_code::media_stop, "Media Stop", {}},
    {key_code::media_toggle_play_pause, "Toggle Media Play/Pause", {}},
};

} // namespace circle::detail
