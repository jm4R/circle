#include <circle/shortcut.hpp>

#include <circle/application.hpp>
#include <circle/window.hpp>

#include <SDL3/SDL_keyboard.h>

#include <algorithm>
#include <cassert>
#include <cctype>
#include <optional>
#include <string_view>

namespace circle {
namespace {

enum modifier_flag : unsigned
{
    modifier_none = 0,
    modifier_ctrl = 1u << 0,
    modifier_shift = 1u << 1,
    modifier_alt = 1u << 2,
    modifier_meta = 1u << 3
};

struct parsed_sequence
{
    SDL_Keycode key{SDLK_UNKNOWN};
    unsigned modifiers{};
};

std::string trim(std::string_view value)
{
    while (!value.empty() &&
           std::isspace(static_cast<unsigned char>(value.front())))
    {
        value.remove_prefix(1);
    }
    while (!value.empty() &&
           std::isspace(static_cast<unsigned char>(value.back())))
    {
        value.remove_suffix(1);
    }
    return std::string{value};
}

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](char ch) {
        return static_cast<char>(
            std::tolower(static_cast<unsigned char>(ch)));
    });
    return value;
}

std::optional<parsed_sequence> parse_sequence(std::string_view source)
{
    parsed_sequence result;
    bool has_key = false;
    std::size_t begin{};

    while (begin <= source.size())
    {
        const auto end = source.find('+', begin);
        const auto token_end =
            end == std::string_view::npos ? source.size() : end;
        auto token = trim(source.substr(begin, token_end - begin));
        auto normalized = lower(token);

        if (normalized == "ctrl" || normalized == "control")
        {
            result.modifiers |= modifier_ctrl;
        }
        else if (normalized == "shift")
        {
            result.modifiers |= modifier_shift;
        }
        else if (normalized == "alt")
        {
            result.modifiers |= modifier_alt;
        }
        else if (normalized == "meta" || normalized == "cmd" ||
                 normalized == "command" || normalized == "super")
        {
            result.modifiers |= modifier_meta;
        }
        else if (!token.empty() && !has_key)
        {
            if (token.size() == 1)
            {
                result.key = static_cast<SDL_Keycode>(
                    std::tolower(static_cast<unsigned char>(token.front())));
            }
            else
            {
                result.key = SDL_GetKeyFromName(token.c_str());
            }
            has_key = result.key != SDLK_UNKNOWN;
        }
        else
        {
            return std::nullopt;
        }

        if (end == std::string_view::npos)
        {
            break;
        }
        begin = end + 1;
    }

    return has_key ? std::optional{result} : std::nullopt;
}

unsigned normalized_modifiers(key_modifiers modifiers)
{
    unsigned result{};
    if ((modifiers & key_modifiers::control) != key_modifiers::none)
        result |= modifier_ctrl;
    if ((modifiers & key_modifiers::shift) != key_modifiers::none)
        result |= modifier_shift;
    if ((modifiers & key_modifiers::alt) != key_modifiers::none)
        result |= modifier_alt;
    if ((modifiers & key_modifiers::meta) != key_modifiers::none)
        result |= modifier_meta;
    return result;
}

bool sequence_matches(const std::string& value, const key_event& event)
{
    const auto parsed = parse_sequence(value);
    return parsed && static_cast<key_code>(parsed->key) == event.key &&
           parsed->modifiers == normalized_modifiers(event.modifiers);
}

} // namespace

shortcut::shortcut(circle::window& owner) : owner_{&owner}
{
    assert(circle::app);
    circle::app->register_shortcut(tracking_from_this<shortcut>());
    sequence.value_changed().connect([this] { update_text(); });
    update_text();
}

shortcut::~shortcut()
{
    if (circle::app)
    {
        circle::app->unregister_shortcut(this);
    }
}

bool shortcut::matches(const circle::window& event_window,
                       const key_event& event) const
{
    if (!*enabled || (event.auto_repeat && !*auto_repeat))
    {
        return false;
    }
    if (*context == shortcut_context::window_shortcut &&
        owner_ != &event_window)
    {
        return false;
    }

    if (!sequence->empty() && sequence_matches(*sequence, event))
    {
        return true;
    }
    return std::any_of(sequences->begin(), sequences->end(),
                       [&](const auto& candidate) {
                           return sequence_matches(candidate, event);
                       });
}

void shortcut::update_text()
{
    portable_text_ = *sequence;
    native_text_ = *sequence;
}

} // namespace circle
