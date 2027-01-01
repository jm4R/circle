#include <circle/sdl_input_adapter.hpp>

#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <private/apple_keys.hpp>
#include <private/gfx.hpp>
#include <private/key_names.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pen.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cctype>
#include <iterator>

namespace circle {

namespace {

constexpr Uint32 invalid_event = 0xffffffff;
Uint32 sdl_circle_event = invalid_event;

mouse_buttons button_mask(Uint8 button)
{
    if (button == 0 || button > 32)
    {
        return mouse_buttons::none;
    }
    return static_cast<mouse_buttons>(1u << (button - 1u));
}

// Like Qt, the numeric keypad stands for the keys printed on it: digits with
// Num Lock, navigation without.
SDL_Keycode without_keypad(SDL_Keycode key, SDL_Keymod modifiers)
{
    struct keypad_key
    {
        SDL_Keycode keypad;
        SDL_Keycode locked;
        SDL_Keycode unlocked;
    };
    static constexpr keypad_key keys[] = {
        {SDLK_KP_0, SDLK_0, SDLK_INSERT},
        {SDLK_KP_1, SDLK_1, SDLK_END},
        {SDLK_KP_2, SDLK_2, SDLK_DOWN},
        {SDLK_KP_3, SDLK_3, SDLK_PAGEDOWN},
        {SDLK_KP_4, SDLK_4, SDLK_LEFT},
        {SDLK_KP_5, SDLK_5, SDLK_CLEAR},
        {SDLK_KP_6, SDLK_6, SDLK_RIGHT},
        {SDLK_KP_7, SDLK_7, SDLK_HOME},
        {SDLK_KP_8, SDLK_8, SDLK_UP},
        {SDLK_KP_9, SDLK_9, SDLK_PAGEUP},
        {SDLK_KP_PERIOD, SDLK_PERIOD, SDLK_DELETE},
        {SDLK_KP_COMMA, SDLK_COMMA, SDLK_DELETE},
        {SDLK_KP_DIVIDE, SDLK_SLASH, SDLK_SLASH},
        {SDLK_KP_MULTIPLY, SDLK_ASTERISK, SDLK_ASTERISK},
        {SDLK_KP_MINUS, SDLK_MINUS, SDLK_MINUS},
        {SDLK_KP_PLUS, SDLK_PLUS, SDLK_PLUS},
        {SDLK_KP_EQUALS, SDLK_EQUALS, SDLK_EQUALS},
    };
    const auto* found = std::ranges::find(keys, key, &keypad_key::keypad);
    if (found == std::end(keys))
    {
        return key;
    }
    return modifiers & SDL_KMOD_NUM ? found->locked : found->unlocked;
}

std::string typed_text(const SDL_KeyboardEvent& source, SDL_Keycode key)
{
    const bool keypad = key != source.key;
    const auto typed =
        keypad ? key
               : SDL_GetKeyFromScancode(source.scancode, source.mod, false);
    constexpr SDL_Keycode first_printable = 0x20;
    if (typed < first_printable || typed == SDLK_DELETE || typed > 0x10ffff)
    {
        return {};
    }
    char encoded[5]{};
    SDL_UCS4ToUTF8(typed, encoded);
    return encoded;
}

key_modifiers current_modifiers()
{
    return detail::system_modifiers(
        static_cast<key_modifiers>(SDL_GetModState()));
}

pointer_event pointer_from_mouse_motion(const SDL_MouseMotionEvent& source)
{
    pointer_event result;
    result.type = pointer_event_type::move;
    result.id = source.which;
    result.position = {source.x, source.y};
    result.buttons = static_cast<mouse_buttons>(source.state);
    result.modifiers = current_modifiers();
    result.pressure = result.buttons == mouse_buttons::none ? 0.0f : 1.0f;
    result.timestamp = source.timestamp;
    return result;
}

pointer_event pointer_from_mouse_button(const SDL_MouseButtonEvent& source)
{
    pointer_event result;
    result.type = source.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                      ? pointer_event_type::press
                      : pointer_event_type::release;
    result.id = source.which;
    result.position = {source.x, source.y};
    result.button = static_cast<mouse_button>(source.button);
    const auto changed = static_cast<std::uint32_t>(button_mask(source.button));
    auto pressed =
        static_cast<std::uint32_t>(SDL_GetMouseState(nullptr, nullptr));
    if (result.type == pointer_event_type::press)
    {
        pressed |= changed;
    }
    else
    {
        pressed &= ~changed;
    }
    result.buttons = static_cast<mouse_buttons>(pressed);
    result.modifiers = current_modifiers();
    result.pressure = result.type == pointer_event_type::press ? 1.0f : 0.0f;
    result.click_count = source.clicks;
    result.timestamp = source.timestamp;
    return result;
}

pointer_event pointer_from_touch(const SDL_TouchFingerEvent& source,
                                 size extent)
{
    pointer_event result;
    switch (source.type)
    {
    case SDL_EVENT_FINGER_DOWN:
        result.type = pointer_event_type::press;
        break;
    case SDL_EVENT_FINGER_UP:
        result.type = pointer_event_type::release;
        break;
    case SDL_EVENT_FINGER_CANCELED:
        result.type = pointer_event_type::cancel;
        break;
    default:
        result.type = pointer_event_type::move;
        break;
    }
    result.device = pointer_device_type::touch;
    result.id = source.fingerID;
#ifdef __EMSCRIPTEN__
    // SDL's browser backend normalizes against the last canvas coordinate.
    extent.width = std::max(0.f, extent.width - 1.f);
    extent.height = std::max(0.f, extent.height - 1.f);
#endif
    result.position = {source.x * extent.width, source.y * extent.height};
    result.button = mouse_button::left;
    result.buttons = result.type == pointer_event_type::release ||
                             result.type == pointer_event_type::cancel
                         ? mouse_buttons::none
                         : mouse_buttons::left;
    result.modifiers = current_modifiers();
    result.pressure = source.pressure;
    result.timestamp = source.timestamp;
    return result;
}

pointer_event pointer_from_pen_motion(const SDL_PenMotionEvent& source)
{
    pointer_event result;
    result.type = pointer_event_type::move;
    result.device = pointer_device_type::pen;
    result.id = source.which;
    result.position = {source.x, source.y};
    result.buttons = (source.pen_state & SDL_PEN_INPUT_DOWN) != 0
                         ? mouse_buttons::left
                         : mouse_buttons::none;
    result.modifiers = current_modifiers();
    result.pressure = result.buttons == mouse_buttons::none ? 0.0f : 1.0f;
    result.timestamp = source.timestamp;
    return result;
}

pointer_event pointer_from_pen_pressure(const SDL_PenAxisEvent& source)
{
    pointer_event result;
    result.type = pointer_event_type::move;
    result.device = pointer_device_type::pen;
    result.id = source.which;
    result.position = {source.x, source.y};
    result.buttons = (source.pen_state & SDL_PEN_INPUT_DOWN) != 0
                         ? mouse_buttons::left
                         : mouse_buttons::none;
    result.modifiers = current_modifiers();
    result.pressure = source.value;
    result.timestamp = source.timestamp;
    return result;
}

pointer_event pointer_from_pen_touch(const SDL_PenTouchEvent& source)
{
    pointer_event result;
    result.type = source.type == SDL_EVENT_PEN_DOWN
                      ? pointer_event_type::press
                      : pointer_event_type::release;
    result.device = pointer_device_type::pen;
    result.id = source.which;
    result.position = {source.x, source.y};
    result.button = mouse_button::left;
    result.buttons = result.type == pointer_event_type::press
                         ? mouse_buttons::left
                         : mouse_buttons::none;
    result.modifiers = current_modifiers();
    result.pressure = result.type == pointer_event_type::press ? 1.0f : 0.0f;
    result.timestamp = source.timestamp;
    return result;
}

} // namespace

struct detail::sdl_input_adapter
{
    static mouse_buttons buttons_before(const scene& target, std::uint64_t id)
    {
        target.runtime_service().require_owner_thread();
        const auto state =
            std::find_if(target.mouse_button_states_.begin(),
                         target.mouse_button_states_.end(),
                         [id](const auto& value) { return value.first == id; });
        return state != target.mouse_button_states_.end() ? state->second
                                                          : mouse_buttons::none;
    }
};

bool detail::register_circle_events()
{
    sdl_circle_event = SDL_RegisterEvents(1);
    return sdl_circle_event != invalid_event;
}

event to_circle_event(const SDL_Event& source, size touch_extent)
{
    event result;

    if ((source.type == SDL_EVENT_MOUSE_MOTION &&
         (source.motion.which == SDL_TOUCH_MOUSEID ||
          source.motion.which == SDL_PEN_MOUSEID)) ||
        ((source.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
          source.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
         (source.button.which == SDL_TOUCH_MOUSEID ||
          source.button.which == SDL_PEN_MOUSEID)))
    {
        return result;
    }

    if (source.type == sdl_circle_event)
    {
        result.type = static_cast<event_type>(source.user.code);
        if (result.type == event_type::timer)
        {
            result.timer.id = static_cast<std::uint32_t>(source.user.reserved);
        }
        else if (result.type == event_type::user)
        {
            result.user_data = {source.user.data1, source.user.data2};
        }
        return result;
    }

    switch (source.type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        result.type = event_type::pointer;
        result.pointer = pointer_from_mouse_motion(source.motion);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        result.type = event_type::pointer;
        result.pointer = pointer_from_mouse_button(source.button);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_CANCELED:
        result.type = event_type::pointer;
        result.pointer = pointer_from_touch(source.tfinger, touch_extent);
        break;
    case SDL_EVENT_PEN_DOWN:
    case SDL_EVENT_PEN_UP:
        result.type = event_type::pointer;
        result.pointer = pointer_from_pen_touch(source.ptouch);
        break;
    case SDL_EVENT_PEN_MOTION:
        result.type = event_type::pointer;
        result.pointer = pointer_from_pen_motion(source.pmotion);
        break;
    case SDL_EVENT_PEN_AXIS:
        if (source.paxis.axis == SDL_PEN_AXIS_PRESSURE)
        {
            result.type = event_type::pointer;
            result.pointer = pointer_from_pen_pressure(source.paxis);
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
    {
        result.type = event_type::wheel;
        result.wheel.position = {source.wheel.mouse_x, source.wheel.mouse_y};
        const float direction =
            source.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
        result.wheel.angle_delta = {-source.wheel.x * direction,
                                    source.wheel.y * direction};
        result.wheel.modifiers = current_modifiers();
        result.wheel.timestamp = source.wheel.timestamp;
        break;
    }
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        result.type = event_type::key;
        {
            const auto key = without_keypad(source.key.key, source.key.mod);
            result.key = {
                static_cast<key_code>(key),
                static_cast<scan_code>(source.key.scancode),
                detail::system_modifiers(
                    static_cast<key_modifiers>(source.key.mod)),
                source.key.repeat,
                false,
                source.type == SDL_EVENT_KEY_DOWN ? key_event_type::press
                                                  : key_event_type::release,
                source.key.timestamp,
                typed_text(source.key, key),
            };
            break;
        }
    case SDL_EVENT_TEXT_INPUT:
        result.type = event_type::text_input;
        result.text_input.text = source.text.text ? source.text.text : "";
        result.text_input.timestamp = source.text.timestamp;
        break;
    case SDL_EVENT_TEXT_EDITING:
        result.type = event_type::input_method;
        result.input_method.composition =
            source.edit.text ? source.edit.text : "";
        result.input_method.selection_start = source.edit.start;
        result.input_method.selection_length = source.edit.length;
        result.input_method.timestamp = source.edit.timestamp;
        break;
    default:
        break;
    }

    return result;
}

SDL_Event to_sdl_event(const event& source) noexcept
{
    SDL_Event result{};
    result.type = sdl_circle_event;
    result.user = SDL_UserEvent{
        sdl_circle_event, 0,       0, 0, static_cast<Sint32>(source.type),
        nullptr,          nullptr,
    };

    if (source.type == event_type::timer)
    {
        result.user.reserved = static_cast<Sint32>(source.timer.id);
    }
    else if (source.type == event_type::user)
    {
        result.user.data1 = source.user_data.data1;
        result.user.data2 = source.user_data.data2;
    }

    return result;
}

std::uint32_t sdl_input_window_id(const SDL_Event& source) noexcept
{
    switch (source.type)
    {
    case SDL_EVENT_MOUSE_MOTION:
        return source.motion.windowID;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return source.button.windowID;
    case SDL_EVENT_MOUSE_WHEEL:
        return source.wheel.windowID;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        return source.key.windowID;
    case SDL_EVENT_TEXT_INPUT:
        return source.text.windowID;
    case SDL_EVENT_TEXT_EDITING:
        return source.edit.windowID;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_CANCELED:
        return source.tfinger.windowID;
    case SDL_EVENT_PEN_DOWN:
    case SDL_EVENT_PEN_UP:
        return source.ptouch.windowID;
    case SDL_EVENT_PEN_MOTION:
        return source.pmotion.windowID;
    case SDL_EVENT_PEN_AXIS:
        return source.paxis.windowID;
    default:
        return 0;
    }
}

bool send_sdl_input_event(scene& target, const SDL_Event& source)
{
    auto translated = to_circle_event(source, {*target.width, *target.height});
    switch (translated.type)
    {
    case event_type::pointer:
        if (source.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            source.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            // SDL_GetMouseState reflects the end of the pumped batch, which
            // can include presses and releases later than this event.
            const auto previous =
                static_cast<unsigned>(detail::sdl_input_adapter::buttons_before(
                    target, translated.pointer.id));
            const auto changed =
                static_cast<unsigned>(button_mask(source.button.button));
            translated.pointer.buttons = static_cast<mouse_buttons>(
                source.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                    ? previous | changed
                    : previous & ~changed);
        }
        target.send_pointer_event(translated.pointer);
        return translated.pointer.accepted;
    case event_type::wheel:
        target.send_wheel_event(translated.wheel);
        return translated.wheel.accepted;
    case event_type::key:
        target.send_key_event(translated.key);
        return translated.key.accepted;
    case event_type::text_input:
        target.send_text_input_event(translated.text_input);
        return translated.text_input.accepted;
    case event_type::input_method:
        target.send_input_method_event(translated.input_method);
        return translated.input_method.accepted;
    default:
        return false;
    }
}

std::string key_name(key_code key)
{
    const auto value = static_cast<std::uint32_t>(key);
    if (value >= 0x21u && value <= 0x7eu)
    {
        const auto character = static_cast<unsigned char>(value);
        return {static_cast<char>(std::toupper(character))};
    }
    for (const auto& entry : detail::named_keys)
    {
        if (entry.key == key)
        {
            return std::string{entry.name};
        }
    }
    return {};
}

} // namespace circle
