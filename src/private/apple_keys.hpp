#pragma once

#include <circle/event.hpp>

#include <optional>
#include <string>

namespace circle::detail {

// Whether the keyboard follows the conventions of macOS, which a browser also
// does on an Apple computer. As in Qt, key_modifiers::control then stands for
// the Command key and key_modifiers::meta for the Control key, so that an
// application writes "Ctrl+S" for every system.
bool apple_keyboard();
void set_apple_keyboard_for_test(std::optional<bool> value);

// Exchanges Control and Command on such a keyboard.
key_modifiers system_modifiers(key_modifiers pressed);

// The key that does the same on other systems, such as Home for
// Command+Left, or nothing when the key needs no translation.
std::optional<key_event> editing_key_elsewhere(const key_event& ev);

// How menus show a shortcut: "⌘S" instead of "Ctrl+S" on macOS, and the text
// itself elsewhere or when it is not a shortcut.
std::string shown_shortcut(const std::string& sequence);

} // namespace circle::detail
