#include <circle/shortcut.hpp>

#include <circle/runtime.hpp>
#include <circle/scene.hpp>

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
    key_code key{key_code::unknown};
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

key_code named_key(const std::string& value)
{
    if (value == "backspace")
        return key_code::backspace;
    if (value == "tab")
        return key_code::tab;
    if (value == "return" || value == "enter")
        return key_code::return_key;
    if (value == "escape" || value == "esc")
        return key_code::escape;
    if (value == "space")
        return key_code::space;
    if (value == "delete" || value == "del")
        return key_code::delete_key;
    if (value == "home")
        return key_code::home;
    if (value == "end")
        return key_code::end;
    if (value == "left")
        return key_code::left;
    if (value == "right")
        return key_code::right;
    if (value == "up")
        return key_code::up;
    if (value == "down")
        return key_code::down;
    if (value.size() >= 2 && value[0] == 'f')
    {
        int number{};
        for (std::size_t index = 1; index < value.size(); ++index)
        {
            if (!std::isdigit(static_cast<unsigned char>(value[index])))
                return key_code::unknown;
            number = number * 10 + (value[index] - '0');
        }
        if (number >= 1 && number <= 12)
            return static_cast<key_code>(
                static_cast<std::uint32_t>(key_code::f1) + number - 1);
    }
    return key_code::unknown;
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
                result.key = static_cast<key_code>(
                    std::tolower(static_cast<unsigned char>(token.front())));
            }
            else
            {
                result.key = named_key(normalized);
            }
            has_key = result.key != key_code::unknown;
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
    return parsed && parsed->key == event.key &&
           parsed->modifiers == normalized_modifiers(event.modifiers);
}

} // namespace

shortcut::shortcut(circle::scene& owner)
    : owner_{&owner}, runtime_{&owner.runtime_service()}
{
    runtime_->register_shortcut(tracking_from_this<shortcut>());
    sequence.value_changed().connect([this] { update_text(); });
    update_text();
}

shortcut::~shortcut()
{
    runtime_->unregister_shortcut(this);
}

bool shortcut::matches(const circle::scene& event_scene,
                       const key_event& event) const
{
    if (!*enabled || (event.auto_repeat && !*auto_repeat))
    {
        return false;
    }
    if (*context == shortcut_context::window_shortcut && owner_ != &event_scene)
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
