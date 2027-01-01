#include <circle/shortcut.hpp>

#include <circle/controls/popup.hpp>
#include <circle/controls/tool_tip.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/apple_keys.hpp"
#include "private/key_names.hpp"
#include "private/popup_panel.hpp"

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

bool equals_ignoring_case(std::string_view lower_value, std::string_view name)
{
    return lower_value.size() == name.size() &&
           std::equal(name.begin(), name.end(), lower_value.begin(),
                      [](char a, char b) {
                          return std::tolower(static_cast<unsigned char>(a)) ==
                                 b;
                      });
}

key_code named_key(std::string_view lower_value)
{
    for (const auto& entry : detail::named_keys)
    {
        if (equals_ignoring_case(lower_value, entry.name) ||
            (!entry.alias.empty() &&
             equals_ignoring_case(lower_value, entry.alias)))
        {
            return entry.key;
        }
    }
    return key_code::unknown;
}

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(), [](char ch) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    });
    return value;
}

std::optional<parsed_sequence> parse_tokens(std::string_view source,
                                            bool key_expected)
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

    return has_key == key_expected ? std::optional{result} : std::nullopt;
}

std::optional<parsed_sequence> parse_sequence(std::string_view source)
{
    const auto text = trim(source);
    if (text == "+")
    {
        return parsed_sequence{key_code{'+'}, modifier_none};
    }
    // Like QKeySequence, a trailing "++" is a modifier delimiter followed by
    // the plus key itself.
    if (text.size() > 2 && text.compare(text.size() - 2, 2, "++") == 0)
    {
        auto result = parse_tokens(
            std::string_view{text}.substr(0, text.size() - 2), false);
        if (result)
        {
            result->key = key_code{'+'};
        }
        return result;
    }
    return parse_tokens(text, true);
}

unsigned normalized_modifiers(key_modifiers modifiers)
{
    unsigned result{};
    if ((modifiers & key_modifiers::control) != key_modifiers::none)
    {
        result |= modifier_ctrl;
    }
    if ((modifiers & key_modifiers::shift) != key_modifiers::none)
    {
        result |= modifier_shift;
    }
    if ((modifiers & key_modifiers::alt) != key_modifiers::none)
    {
        result |= modifier_alt;
    }
    if ((modifiers & key_modifiers::meta) != key_modifiers::none)
    {
        result |= modifier_meta;
    }
    return result;
}

bool sequence_matches(const std::string& value, const key_event& event)
{
    const auto parsed = parse_sequence(value);
    if (!parsed)
    {
        return false;
    }
    const auto modifiers = normalized_modifiers(event.modifiers);
    if (parsed->key == event.key && parsed->modifiers == modifiers)
    {
        return true;
    }
    // As in Qt, "Ctrl++" also means the key that types a plus with Shift.
    if ((modifiers & modifier_shift) == 0 || event.text.size() != 1)
    {
        return false;
    }
    const auto typed = static_cast<unsigned char>(event.text.front());
    return !std::isalpha(typed) &&
           parsed->key == static_cast<key_code>(typed) &&
           (parsed->modifiers | modifier_shift) == modifiers;
}

// QKeySequence::PortableText: Qt's modifier order and key names, and an
// empty text for a sequence that does not parse.
std::string portable_text_of(std::string_view sequence)
{
    const auto parsed = parse_sequence(sequence);
    if (!parsed)
    {
        return {};
    }
    std::string text;
    if (parsed->modifiers & modifier_meta)
    {
        text += "Meta+";
    }
    if (parsed->modifiers & modifier_ctrl)
    {
        text += "Ctrl+";
    }
    if (parsed->modifiers & modifier_alt)
    {
        text += "Alt+";
    }
    if (parsed->modifiers & modifier_shift)
    {
        text += "Shift+";
    }
    switch (parsed->key)
    {
    case key_code::escape:
        return text + "Esc";
    case key_code::delete_key:
        return text + "Del";
    case key_code::insert:
        return text + "Ins";
    default:
        return text + key_name(parsed->key);
    }
}

// QKeySequence::NativeText on macOS.
std::string apple_text_of(std::string_view sequence)
{
    const auto parsed = parse_sequence(sequence);
    if (!parsed)
    {
        return {};
    }
    std::string text;
    text += parsed->modifiers & modifier_meta ? "⌃" : "";
    text += parsed->modifiers & modifier_alt ? "⌥" : "";
    text += parsed->modifiers & modifier_shift ? "⇧" : "";
    text += parsed->modifiers & modifier_ctrl ? "⌘" : "";
    switch (parsed->key)
    {
    case key_code::return_key:
        return text + "↩";
    case key_code::keypad_enter:
        return text + "⌤";
    case key_code::escape:
        return text + "⎋";
    case key_code::backspace:
        return text + "⌫";
    case key_code::delete_key:
        return text + "⌦";
    case key_code::tab:
        return text + "⇥";
    case key_code::left:
        return text + "←";
    case key_code::right:
        return text + "→";
    case key_code::up:
        return text + "↑";
    case key_code::down:
        return text + "↓";
    case key_code::home:
        return text + "↖";
    case key_code::end:
        return text + "↘";
    case key_code::page_up:
        return text + "⇞";
    case key_code::page_down:
        return text + "⇟";
    default:
        return text + key_name(parsed->key);
    }
}

bool contains_item(const item& ancestor, const item* value)
{
    while (value && value != &ancestor)
    {
        value = value->parent().get();
    }
    return value != nullptr;
}

// Like QQuickShortcutContext: the topmost open popup that is modal or closes
// on Escape blocks window shortcuts outside it, while tool tips never block.
bool blocked_by_popup(const circle::scene& owner, const item* parent)
{
    if (!owner.overlay())
    {
        return false;
    }
    const item* blocking = nullptr;
    for (const auto& child : owner.overlay()->children())
    {
        const auto* candidate = detail::popup_in_overlay(child.get());
        if (candidate && *candidate->visible &&
            !dynamic_cast<const tool_tip*>(candidate) &&
            (*candidate->modal ||
             (*candidate->close_policy & popup::close_on_escape)) &&
            (!blocking || *child->z >= *blocking->z))
        {
            blocking = child.get();
        }
    }
    return blocking && !contains_item(*blocking, parent);
}

} // namespace

shortcut::shortcut(circle::scene& owner)
    : owner_{&owner}, runtime_{&owner.runtime_service()}
{
    initialize();
}

shortcut::shortcut(item& parent)
    : parent_{item::tracking_from(&parent)},
      runtime_{parent.scene() ? &parent.scene()->runtime_service()
                              : &runtime::current_required()}
{
    initialize();
}

void shortcut::initialize()
{
    runtime_->register_shortcut(tracking_from_this<shortcut>());
    sequence.value_changed().connect([this] { update_text(); });
    update_text();
}

shortcut::~shortcut()
{
    if (runtime_)
    {
        runtime_->unregister_shortcut(this);
    }
}

const scene* shortcut::owner_scene() const
{
    return parent_ ? parent_->scene() : owner_;
}

bool shortcut::matches(const circle::scene& event_scene,
                       const key_event& event) const
{
    if (!*enabled || (event.auto_repeat && !*auto_repeat))
    {
        return false;
    }
    if (*context == shortcut_context::window_shortcut &&
        (owner_scene() != &event_scene ||
         blocked_by_popup(event_scene, parent_.get())))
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
    portable_text.set(portable_text_of(*sequence));
    native_text.set(detail::apple_keyboard() ? apple_text_of(*sequence)
                                             : *portable_text);
}

namespace detail {

std::string shown_shortcut(const std::string& sequence)
{
    if (!apple_keyboard())
    {
        return sequence;
    }
    auto text = apple_text_of(sequence);
    return text.empty() ? sequence : text;
}

} // namespace detail

} // namespace circle
