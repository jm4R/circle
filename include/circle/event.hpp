#pragma once

#include <circle/utils/gfx.hpp>

#include <cstdint>
#include <string>

namespace circle {

namespace detail {
bool register_circle_events();
}

using scan_code = std::uint32_t;

enum class key_code : std::uint32_t
{
    unknown = 0x00000000u,
    backspace = 0x00000008u,
    return_key = 0x0000000du,
    escape = 0x0000001bu,
    space = 0x00000020u,
    a = 0x00000061u,
    c = 0x00000063u,
    v = 0x00000076u,
    x = 0x00000078u,
    z = 0x0000007au,
    delete_key = 0x0000007fu,
    home = 0x4000004au,
    end = 0x4000004du,
    right = 0x4000004fu,
    left = 0x40000050u,
    down = 0x40000051u,
    up = 0x40000052u,
    keypad_enter = 0x40000058u,
    return2 = 0x4000009eu,
};

enum class key_modifiers : std::uint32_t
{
    none = 0x0000u,
    left_shift = 0x0001u,
    right_shift = 0x0002u,
    shift = 0x0003u,
    left_control = 0x0040u,
    right_control = 0x0080u,
    control = 0x00c0u,
    left_alt = 0x0100u,
    right_alt = 0x0200u,
    alt = 0x0300u,
    left_meta = 0x0400u,
    right_meta = 0x0800u,
    meta = 0x0c00u,
    any = 0xffffffffu,
};

constexpr key_modifiers operator|(key_modifiers lhs,
                                  key_modifiers rhs) noexcept
{
    return static_cast<key_modifiers>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

constexpr key_modifiers operator&(key_modifiers lhs,
                                  key_modifiers rhs) noexcept
{
    return static_cast<key_modifiers>(static_cast<std::uint32_t>(lhs) &
                                      static_cast<std::uint32_t>(rhs));
}

constexpr key_modifiers& operator|=(key_modifiers& lhs,
                                    key_modifiers rhs) noexcept
{
    return lhs = lhs | rhs;
}

enum class mouse_button : std::uint8_t
{
    none = 0,
    left = 1,
    middle = 2,
    right = 3,
};

enum class mouse_buttons : std::uint32_t
{
    none = 0,
    left = 1u << 0u,
    middle = 1u << 1u,
    right = 1u << 2u,
};

constexpr mouse_buttons operator|(mouse_buttons lhs,
                                  mouse_buttons rhs) noexcept
{
    return static_cast<mouse_buttons>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

constexpr mouse_buttons operator&(mouse_buttons lhs,
                                  mouse_buttons rhs) noexcept
{
    return static_cast<mouse_buttons>(static_cast<std::uint32_t>(lhs) &
                                      static_cast<std::uint32_t>(rhs));
}

constexpr mouse_buttons& operator|=(mouse_buttons& lhs,
                                    mouse_buttons rhs) noexcept
{
    return lhs = lhs | rhs;
}

enum class event_type : std::uint32_t
{
    sdl,
    timer,
    user = 1000
};

struct key_event
{
    key_code key{};
    scan_code scancode{};
    key_modifiers modifiers{};
    bool auto_repeat{};
    bool accepted{};
};

struct timer_event
{
    gfx::timer_id id{};
};

struct user_event
{
    void* data1{};
    void* data2{};
};

struct event
{
    event_type type{};
    union
    {
        const gfx::event* sdl{};
        timer_event timer;
        user_event user_data;
    };
};

event to_circle_event(const gfx::event& ev) noexcept;
gfx::event to_sdl_event(const event& ev) noexcept;
std::string key_name(key_code key);

} // namespace circle
