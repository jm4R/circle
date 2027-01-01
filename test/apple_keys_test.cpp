#include "private/apple_keys.hpp"

#include <circle/controls/button.hpp>
#include <circle/controls/menu_item.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/platform_services.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/shortcut.hpp>

#include <catch2/catch.hpp>

#include <string>
#include <string_view>

using namespace circle;

namespace {

// Keys as the keyboard sends them: with Command, Control and Option.
constexpr auto command_key = key_modifiers::left_meta;
constexpr auto control_key = key_modifiers::left_control;
constexpr auto option_key = key_modifiers::left_alt;
constexpr auto shift_key = key_modifiers::left_shift;

struct apple_fixture
{
    apple_fixture()
    {
        detail::set_apple_keyboard_for_test(true);
        platform_services services;
        services.write_clipboard = [this](std::string_view value) {
            clipboard = value;
        };
        services.read_clipboard = [this] { return clipboard; };
        view.set_platform_services(services);
    }
    ~apple_fixture() { detail::set_apple_keyboard_for_test(false); }

    bool press(key_code key, key_modifiers pressed = key_modifiers::none)
    {
        key_event value;
        value.type = key_event_type::press;
        value.key = key;
        value.modifiers = detail::system_modifiers(pressed);
        view.send_key_event(value);
        return value.accepted;
    }

    std::string clipboard;
    runtime host;
    scene view{host, 300, 200};
};

} // namespace

TEST_CASE("Command stands for Ctrl on an Apple keyboard", "[apple]")
{
    detail::set_apple_keyboard_for_test(true);
    CHECK(detail::system_modifiers(key_modifiers::left_meta) ==
          key_modifiers::left_control);
    CHECK(detail::system_modifiers(key_modifiers::right_control | shift_key) ==
          (key_modifiers::right_meta | shift_key));
    detail::set_apple_keyboard_for_test(false);
    CHECK(detail::system_modifiers(key_modifiers::left_meta) ==
          key_modifiers::left_meta);
    CHECK_FALSE(detail::editing_key_elsewhere(
        {key_code::left, {}, key_modifiers::left_alt}));
    detail::set_apple_keyboard_for_test(false);
}

TEST_CASE("Command edits text on an Apple keyboard", "[apple]")
{
    apple_fixture test;
    const auto field = test.view.content_item()->add<text_field>();
    field->text = "one two";
    field->force_active_focus();
    CHECK(test.press(key_code::a, command_key));
    CHECK(*field->selected_text == "one two");
    CHECK(test.press(key_code::c, command_key));
    CHECK(test.clipboard == "one two");
    CHECK(test.press(key_code::x, command_key));
    CHECK(field->text->empty());
    CHECK(test.press(key_code::v, command_key));
    CHECK(*field->text == "one two");
    CHECK(test.press(key_code::z, command_key));
    CHECK(field->text->empty());
    CHECK(test.press(key_code::z, command_key | shift_key));
    CHECK(*field->text == "one two");
}

TEST_CASE("The caret moves as on macOS", "[apple]")
{
    apple_fixture test;
    const auto area = test.view.content_item()->add<text_area>();
    area->text = "first line\nsecond line";
    area->force_active_focus();
    area->cursor_position = 15;
    const auto after = [&](key_code key, key_modifiers pressed) {
        area->cursor_position = 15;
        CHECK(test.press(key, pressed));
        return *area->cursor_position;
    };
    CHECK(after(key_code::left, command_key) == 11);
    CHECK(after(key_code::right, command_key) == 22);
    CHECK(after(key_code::a, control_key) == 11);
    CHECK(after(key_code::e, control_key) == 22);
    CHECK(after(key_code::up, command_key) == 0);
    CHECK(after(key_code::down, command_key) == 22);
    CHECK(after(key_code::home, key_modifiers::none) == 0);
    CHECK(after(key_code::end, key_modifiers::none) == 22);
    CHECK(after(key_code::left, option_key) == 11);
    CHECK(after(key_code::right, option_key) == 18);
    CHECK(after(key_code::f, control_key) == 16);
    CHECK(after(key_code::left, command_key | shift_key) == 11);
    CHECK(*area->selected_text == "seco");
}

TEST_CASE("Backspace deletes words and lines as on macOS", "[apple]")
{
    apple_fixture test;
    const auto field = test.view.content_item()->add<text_field>();
    field->text = "one two three";
    field->force_active_focus();
    CHECK(test.press(key_code::backspace, option_key));
    CHECK(*field->text == "one two ");
    CHECK(test.press(key_code::backspace, command_key));
    CHECK(field->text->empty());
    field->text = "one two";
    field->cursor_position = 3;
    CHECK(test.press(key_code::home));
    CHECK(*field->cursor_position == 0);
    CHECK(test.press(key_code::d, control_key));
    CHECK(*field->text == "ne two");
    field->read_only = true;
    field->cursor_position = 3;
    test.press(key_code::backspace, command_key);
    CHECK(*field->text == "ne two");
    CHECK(field->selected_text->empty());
}

TEST_CASE("Shortcuts use Command and its symbol on macOS", "[apple]")
{
    apple_fixture test;
    const auto save = test.view.content_item()->add<shortcut>();
    save->sequence = "Ctrl+Shift+S";
    int activated = 0;
    save->activated += [&] { ++activated; };
    test.press(key_code::s, control_key | shift_key);
    CHECK(activated == 0);
    test.press(key_code::s, command_key | shift_key);
    CHECK(activated == 1);
    CHECK(*save->native_text == "⇧⌘S");
    CHECK(*save->portable_text == "Ctrl+Shift+S");
    CHECK(detail::shown_shortcut("Ctrl+Left") == "⌘←");
    CHECK(detail::shown_shortcut("by mouse") == "by mouse");
    detail::set_apple_keyboard_for_test(false);
    CHECK(detail::shown_shortcut("Ctrl+Left") == "Ctrl+Left");
}

TEST_CASE("Option types instead of pressing buttons on macOS", "[apple]")
{
    apple_fixture test;
    const auto press = test.view.content_item()->add<button>();
    press->text = "&Load";
    int clicks = 0;
    press->clicked += [&] { ++clicks; };
    test.press(key_code::l, option_key);
    CHECK(clicks == 0);
    detail::set_apple_keyboard_for_test(false);
    test.press(key_code::l, option_key);
    CHECK(clicks == 1);
}
