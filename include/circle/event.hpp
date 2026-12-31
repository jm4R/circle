#pragma once

#include <circle/export.hpp>

#include <circle/geometry.hpp>

#include <cstdint>
#include <string>

namespace circle {

using scan_code = std::uint32_t;

enum class focus_reason
{
    mouse,
    tab,
    backtab,
    active_window,
    popup,
    shortcut,
    menu_bar,
    other,
    no_focus
};

// Qt::FocusPolicy bit values; wheel_focus is accepted but behaves like
// strong_focus because wheel events do not move focus.
enum class focus_policy : std::uint32_t
{
    no_focus = 0x0u,
    tab_focus = 0x1u,
    click_focus = 0x2u,
    strong_focus = 0xbu,
    wheel_focus = 0xfu
};

constexpr bool has_focus_policy(focus_policy policy, focus_policy flag) noexcept
{
    return (static_cast<std::uint32_t>(policy) &
            static_cast<std::uint32_t>(flag)) != 0;
}

// The key without the effect of Shift, like Qt::Key for letters. Keys of the
// numeric keypad other than keypad_enter arrive as the digit, operator or
// navigation key they stand for with the current Num Lock state.
enum class key_code : std::uint32_t
{
    unknown = 0x00000000u,
    backspace = 0x00000008u,
    tab = 0x00000009u,
    return_key = 0x0000000du,
    escape = 0x0000001bu,
    space = 0x00000020u,
    exclam = 0x00000021u,
    quote_dbl = 0x00000022u,
    number_sign = 0x00000023u,
    dollar = 0x00000024u,
    percent = 0x00000025u,
    ampersand = 0x00000026u,
    apostrophe = 0x00000027u,
    paren_left = 0x00000028u,
    paren_right = 0x00000029u,
    asterisk = 0x0000002au,
    plus = 0x0000002bu,
    comma = 0x0000002cu,
    minus = 0x0000002du,
    period = 0x0000002eu,
    slash = 0x0000002fu,
    digit_0 = 0x00000030u,
    digit_1 = 0x00000031u,
    digit_2 = 0x00000032u,
    digit_3 = 0x00000033u,
    digit_4 = 0x00000034u,
    digit_5 = 0x00000035u,
    digit_6 = 0x00000036u,
    digit_7 = 0x00000037u,
    digit_8 = 0x00000038u,
    digit_9 = 0x00000039u,
    colon = 0x0000003au,
    semicolon = 0x0000003bu,
    less = 0x0000003cu,
    equal = 0x0000003du,
    greater = 0x0000003eu,
    question = 0x0000003fu,
    at = 0x00000040u,
    bracket_left = 0x0000005bu,
    backslash = 0x0000005cu,
    bracket_right = 0x0000005du,
    ascii_circum = 0x0000005eu,
    underscore = 0x0000005fu,
    quote_left = 0x00000060u,
    a = 0x00000061u,
    b = 0x00000062u,
    c = 0x00000063u,
    d = 0x00000064u,
    e = 0x00000065u,
    f = 0x00000066u,
    g = 0x00000067u,
    h = 0x00000068u,
    i = 0x00000069u,
    j = 0x0000006au,
    k = 0x0000006bu,
    l = 0x0000006cu,
    m = 0x0000006du,
    n = 0x0000006eu,
    o = 0x0000006fu,
    p = 0x00000070u,
    q = 0x00000071u,
    r = 0x00000072u,
    s = 0x00000073u,
    t = 0x00000074u,
    u = 0x00000075u,
    v = 0x00000076u,
    w = 0x00000077u,
    x = 0x00000078u,
    y = 0x00000079u,
    z = 0x0000007au,
    brace_left = 0x0000007bu,
    bar = 0x0000007cu,
    brace_right = 0x0000007du,
    ascii_tilde = 0x0000007eu,
    delete_key = 0x0000007fu,
    home = 0x4000004au,
    f1 = 0x4000003au,
    f2 = 0x4000003bu,
    f3 = 0x4000003cu,
    f4 = 0x4000003du,
    f5 = 0x4000003eu,
    f6 = 0x4000003fu,
    f7 = 0x40000040u,
    f8 = 0x40000041u,
    f9 = 0x40000042u,
    f10 = 0x40000043u,
    f11 = 0x40000044u,
    f12 = 0x40000045u,
    end = 0x4000004du,
    right = 0x4000004fu,
    left = 0x40000050u,
    down = 0x40000051u,
    up = 0x40000052u,
    keypad_enter = 0x40000058u,
    page_up = 0x4000004bu,
    page_down = 0x4000004eu,
    return2 = 0x4000009eu,
    menu = 0x40000065u,
    caps_lock = 0x40000039u,
    print = 0x40000046u,
    scroll_lock = 0x40000047u,
    pause = 0x40000048u,
    insert = 0x40000049u,
    num_lock = 0x40000053u,
    f13 = 0x40000068u,
    f14 = 0x40000069u,
    f15 = 0x4000006au,
    f16 = 0x4000006bu,
    f17 = 0x4000006cu,
    f18 = 0x4000006du,
    f19 = 0x4000006eu,
    f20 = 0x4000006fu,
    f21 = 0x40000070u,
    f22 = 0x40000071u,
    f23 = 0x40000072u,
    f24 = 0x40000073u,
    help = 0x40000075u,
    volume_mute = 0x4000007fu,
    volume_up = 0x40000080u,
    volume_down = 0x40000081u,
    clear = 0x4000009cu,
    left_control = 0x400000e0u,
    left_shift = 0x400000e1u,
    left_alt = 0x400000e2u,
    left_meta = 0x400000e3u,
    right_control = 0x400000e4u,
    right_shift = 0x400000e5u,
    right_alt = 0x400000e6u,
    right_meta = 0x400000e7u,
    media_play = 0x40000106u,
    media_pause = 0x40000107u,
    media_next = 0x4000010bu,
    media_previous = 0x4000010cu,
    media_stop = 0x4000010du,
    media_toggle_play_pause = 0x4000010fu,
    back = 0x4000011au,
    forward = 0x4000011bu,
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

constexpr key_modifiers operator|(key_modifiers lhs, key_modifiers rhs) noexcept
{
    return static_cast<key_modifiers>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

constexpr key_modifiers operator&(key_modifiers lhs, key_modifiers rhs) noexcept
{
    return static_cast<key_modifiers>(static_cast<std::uint32_t>(lhs) &
                                      static_cast<std::uint32_t>(rhs));
}

constexpr key_modifiers& operator|=(key_modifiers& lhs,
                                    key_modifiers rhs) noexcept
{
    return lhs = lhs | rhs;
}

enum class input_method_hints : std::uint32_t
{
    none = 0x0u,
    hidden_text = 0x1u,
    sensitive_data = 0x2u,
    no_auto_uppercase = 0x4u,
    prefer_numbers = 0x8u,
    prefer_uppercase = 0x10u,
    prefer_lowercase = 0x20u,
    no_predictive_text = 0x40u,
    date = 0x80u,
    time = 0x100u,
    prefer_latin = 0x200u,
    multi_line = 0x400u,
    no_edit_menu = 0x800u,
    no_text_handles = 0x1000u,
    digits_only = 0x10000u,
    formatted_numbers_only = 0x20000u,
    uppercase_only = 0x40000u,
    lowercase_only = 0x80000u,
    dialable_characters_only = 0x100000u,
    email_characters_only = 0x200000u,
    url_characters_only = 0x400000u,
    latin_only = 0x800000u,
};

constexpr input_method_hints operator|(input_method_hints lhs,
                                       input_method_hints rhs) noexcept
{
    return static_cast<input_method_hints>(static_cast<std::uint32_t>(lhs) |
                                           static_cast<std::uint32_t>(rhs));
}

constexpr input_method_hints operator&(input_method_hints lhs,
                                       input_method_hints rhs) noexcept
{
    return static_cast<input_method_hints>(static_cast<std::uint32_t>(lhs) &
                                           static_cast<std::uint32_t>(rhs));
}

constexpr input_method_hints& operator|=(input_method_hints& lhs,
                                         input_method_hints rhs) noexcept
{
    return lhs = lhs | rhs;
}

enum class mouse_button : std::uint8_t
{
    none = 0,
    left = 1,
    middle = 2,
    right = 3,
    x1 = 4,
    x2 = 5,
};

enum class mouse_buttons : std::uint32_t
{
    none = 0,
    left = 1u << 0u,
    middle = 1u << 1u,
    right = 1u << 2u,
    x1 = 1u << 3u,
    x2 = 1u << 4u,
};

constexpr mouse_buttons operator|(mouse_buttons lhs, mouse_buttons rhs) noexcept
{
    return static_cast<mouse_buttons>(static_cast<std::uint32_t>(lhs) |
                                      static_cast<std::uint32_t>(rhs));
}

constexpr mouse_buttons operator&(mouse_buttons lhs, mouse_buttons rhs) noexcept
{
    return static_cast<mouse_buttons>(static_cast<std::uint32_t>(lhs) &
                                      static_cast<std::uint32_t>(rhs));
}

constexpr mouse_buttons& operator|=(mouse_buttons& lhs,
                                    mouse_buttons rhs) noexcept
{
    return lhs = lhs | rhs;
}

enum class pointer_event_type : std::uint8_t
{
    move,
    press,
    release,
    cancel,
};

enum class pointer_device_type : std::uint8_t
{
    mouse,
    touch,
    pen,
};

struct pointer_event
{
    pointer_event_type type{};
    pointer_device_type device{pointer_device_type::mouse};
    std::uint64_t id{};
    point position{};
    mouse_button button{};
    mouse_buttons buttons{};
    key_modifiers modifiers{};
    float pressure{};
    // Consecutive presses of the same button as counted by the platform,
    // honoring its double-click interval: 1 for a single press, 2 for a
    // double press, and so on. Zero when unknown; treat it as 1.
    std::uint8_t click_count{};
    // Monotonic nanoseconds in the host clock domain; zero means unknown.
    std::uint64_t timestamp{};
    // Set by Circle when the event was consumed.
    bool accepted{};
};

enum class wheel_phase : std::uint8_t
{
    none,
    begin,
    update,
    end,
    momentum,
};

struct wheel_event
{
    point position{};
    // Logical scene pixels, when the platform provides precise scrolling.
    point pixel_delta{};
    // Platform-independent scroll steps, positive left/up, not degrees or
    // Qt angleDelta units.
    point angle_delta{};
    key_modifiers modifiers{};
    wheel_phase phase{};
    // Monotonic nanoseconds in the host clock domain; zero means unknown.
    std::uint64_t timestamp{};
    bool accepted{};
};

enum class key_event_type : std::uint8_t
{
    press,
    release,
};

struct key_event
{
    key_code key{};
    scan_code scancode{};
    key_modifiers modifiers{};
    bool auto_repeat{};
    bool accepted{};
    key_event_type type{};
    // Monotonic nanoseconds in the host clock domain; zero means unknown.
    std::uint64_t timestamp{};
    // UTF-8 character the key produces with the held Shift, Caps Lock or AltGr;
    // empty for other keys. Text input also depends on the input method, so
    // editors use text_input_event instead.
    std::string text;
};

// QML MouseEvent: the payload of item-level mouse signals such as
// mouse_area::pressed_changed, in the receiving item's local coordinates.
struct mouse_event
{
    float x{};
    float y{};
    mouse_button button{};
    mouse_buttons buttons{};
    key_modifiers modifiers{};
    bool was_held{};
    // A handler sets it to false to reject the event, as in QML.
    bool accepted{true};
    bool is_click{};
};

struct text_input_event
{
    std::string text;
    // Qt-style commit replacement: before inserting `text`, the editor
    // removes replacement_length UTF-16 units starting replacement_start
    // units from the cursor (negative = before it), e.g. for autocorrect.
    int replacement_start{};
    int replacement_length{};
    // Monotonic nanoseconds in the host clock domain; zero means unknown.
    std::uint64_t timestamp{};
    bool accepted{};
};

struct input_method_event
{
    std::string composition;
    int selection_start{-1};
    int selection_length{-1};
    // Monotonic nanoseconds in the host clock domain; zero means unknown.
    std::uint64_t timestamp{};
    bool accepted{};
};

// What the item with active focus tells an input method, in the spirit of
// QInputMethodQueryEvent. Positions count UTF-16 units of surrounding_text.
struct input_method_state
{
    // An editor with active focus accepts text input.
    bool enabled{};
    input_method_hints hints{};
    // The caret rectangle in logical scene coordinates.
    rect cursor_rectangle;
    // Text around the caret: the editor's text up to a bounded window on
    // each side; empty for hidden (password) text.
    std::string surrounding_text;
    int cursor_position{};
    int anchor_position{};

    bool operator==(const input_method_state& other) const
    {
        return enabled == other.enabled && hints == other.hints &&
               cursor_rectangle == other.cursor_rectangle &&
               surrounding_text == other.surrounding_text &&
               cursor_position == other.cursor_position &&
               anchor_position == other.anchor_position;
    }
    bool operator!=(const input_method_state& other) const
    {
        return !(*this == other);
    }
};

struct timer_event
{
    std::uint32_t id{};
};

struct user_event
{
    void* data1{};
    void* data2{};
};

enum class event_type : std::uint32_t
{
    none,
    pointer,
    wheel,
    key,
    text_input,
    input_method,
    timer,
    user = 1000,
};

struct event
{
    event_type type{};
    pointer_event pointer;
    wheel_event wheel;
    key_event key;
    text_input_event text_input;
    input_method_event input_method;
    timer_event timer;
    user_event user_data;
};

CIRCLE_API std::string key_name(key_code key);

} // namespace circle
