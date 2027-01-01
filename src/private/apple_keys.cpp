#include "private/apple_keys.hpp"

#ifdef __EMSCRIPTEN__
#    include <emscripten.h>
#endif

namespace circle::detail {

namespace {

std::optional<bool> test_value;

bool detect_apple_keyboard()
{
#if defined(__APPLE__)
    return true;
#elif defined(__EMSCRIPTEN__)
    return EM_ASM_INT({
               return / Mac | iPhone | iPad /.test(navigator.platform) ? 1 : 0;
           }) != 0;
#else
    return false;
#endif
}

bool holds(const key_event& ev, key_modifiers modifier)
{
    return (ev.modifiers & modifier) != key_modifiers::none;
}

} // namespace

bool apple_keyboard()
{
    static const bool detected = detect_apple_keyboard();
    return test_value.value_or(detected);
}

void set_apple_keyboard_for_test(std::optional<bool> value)
{
    test_value = value;
}

key_modifiers system_modifiers(key_modifiers pressed)
{
    if (!apple_keyboard())
    {
        return pressed;
    }
    constexpr auto control = static_cast<std::uint32_t>(key_modifiers::control);
    constexpr auto meta = static_cast<std::uint32_t>(key_modifiers::meta);
    constexpr int distance = 4;
    static_assert(control << distance == meta);
    const auto value = static_cast<std::uint32_t>(pressed);
    return static_cast<key_modifiers>((value & ~(control | meta)) |
                                      (value & control) << distance |
                                      (value & meta) >> distance);
}

// The macOS column of Qt's table of standard keys.
std::optional<key_event> editing_key_elsewhere(const key_event& ev)
{
    if (!apple_keyboard())
    {
        return {};
    }
    const bool command = holds(ev, key_modifiers::control);
    const bool control = holds(ev, key_modifiers::meta);
    const bool option = holds(ev, key_modifiers::alt);
    const auto shift = ev.modifiers & key_modifiers::shift;
    const auto as = [&](key_code key, bool with_control) {
        auto result = ev;
        result.key = key;
        result.modifiers =
            with_control ? shift | key_modifiers::left_control : shift;
        return std::optional{result};
    };
    if (command + control + option > 1)
    {
        return {};
    }
    switch (ev.key)
    {
    case key_code::left:
    case key_code::right:
        if (option)
        {
            return as(ev.key, true);
        }
        if (command || control)
        {
            return as(ev.key == key_code::left ? key_code::home : key_code::end,
                      false);
        }
        return {};
    case key_code::up:
    case key_code::down:
        return command
                   ? as(ev.key == key_code::up ? key_code::home : key_code::end,
                        true)
                   : std::nullopt;
    case key_code::home:
    case key_code::end:
        return command || control || option ? std::nullopt : as(ev.key, true);
    case key_code::backspace:
        return option ? as(ev.key, true) : std::nullopt;
    default:
        break;
    }
    if (!control)
    {
        return {};
    }
    switch (ev.key)
    {
    case key_code::a:
        return as(key_code::home, false);
    case key_code::e:
        return as(key_code::end, false);
    case key_code::f:
        return as(key_code::right, false);
    case key_code::b:
        return as(key_code::left, false);
    case key_code::p:
        return as(key_code::up, false);
    case key_code::n:
        return as(key_code::down, false);
    case key_code::d:
        return as(key_code::delete_key, false);
    case key_code::h:
        return as(key_code::backspace, false);
    default:
        return {};
    }
}

} // namespace circle::detail
