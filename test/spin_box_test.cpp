#include <circle/accessibility.hpp>
#include <circle/controls/double_spin_box.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <type_traits>

using namespace circle;

TEST_CASE("spin box uses QML integer defaults")
{
    trackable<spin_box> value;

    REQUIRE(value->from == 0);
    REQUIRE(value->to == 99);
    REQUIRE(value->value == 0);
    REQUIRE(value->step_size == 1);
    REQUIRE_FALSE(value->editable);
    REQUIRE_FALSE(value->wrap);
}

TEST_CASE("spin box normalizes its integer range and formats its value")
{
    trackable<spin_box> value;
    value->from = -10;
    value->to = 10;
    value->value = 12;

    REQUIRE(value->value == 10);
    REQUIRE(value->editor()->text == "10");
    REQUIRE_FALSE(value->increase_button()->enabled);
}

TEST_CASE(
    "spin box steps and wraps programmatically without user modifications")
{
    trackable<spin_box> value;
    value->from = 0;
    value->to = 2;
    value->value = 2;
    value->wrap = true;
    int modifications = 0;
    value->value_modified += [&] { ++modifications; };

    value->increase();
    REQUIRE(value->value == 0);
    REQUIRE(modifications == 0);

    value->decrease();
    REQUIRE(value->value == 2);
    REQUIRE(modifications == 0);
}

TEST_CASE("spin box commits editor text, non-numbers as 0 like Qt")
{
    trackable<spin_box> value;
    value->editor()->text = "42";
    value->editor()->editing_finished();
    REQUIRE(value->value == 42);
    REQUIRE(value->editor()->text == "42");

    // QQuickSpinBox::valueFromText uses QLocale::toInt, which yields 0.
    value->editor()->text = "not a number";
    value->editor()->editing_finished();
    REQUIRE(value->value == 0);
    REQUIRE(value->editor()->text == "0");
}

TEST_CASE("spin box clamps typed values when stepping wraps")
{
    trackable<spin_box> value;
    value->from = 23;
    value->to = 0;
    value->value = 20;
    value->editable = true;
    value->wrap = true;
    int modifications = 0;
    value->value_modified += [&] { ++modifications; };

    value->editor()->text = "24";
    value->editor()->editing_finished();
    REQUIRE(value->value == 23);
    REQUIRE(value->editor()->text == "23");
    REQUIRE(modifications == 1);

    value->editor()->text = "24";
    value->editor()->editing_finished();
    REQUIRE(value->value == 23);
    REQUIRE(value->editor()->text == "23");
    REQUIRE(modifications == 1);

    value->decrease();
    REQUIRE(value->value == 0);
    value->editor()->text = "-1";
    value->editor()->editing_finished();
    REQUIRE(value->value == 0);
    REQUIRE(value->editor()->text == "0");
    REQUIRE(modifications == 1);
}

TEST_CASE("spin box editable state and bounds update its children")
{
    trackable<spin_box> value;
    value->editable = false;
    REQUIRE(value->editor()->read_only);

    value->value = 0;
    REQUIRE_FALSE(value->decrease_button()->enabled);
    REQUIRE(value->increase_button()->enabled);

    value->enabled = false;
    REQUIRE_FALSE(value->editor()->enabled);
    REQUIRE_FALSE(value->increase_button()->enabled);
}

TEST_CASE("spin box stacks its step buttons at the right edge")
{
    trackable<spin_box> value;
    value->width = 180;
    value->height = 36;

    const auto up = value->increase_button();
    const auto down = value->decrease_button();
    REQUIRE(up->x == Approx(157.0f));
    REQUIRE(up->y == Approx(1.0f));
    REQUIRE(up->width == Approx(22.0f));
    REQUIRE(up->height == Approx(17.0f));
    REQUIRE(down->x == up->x);
    REQUIRE(down->y == Approx(18.0f));
    REQUIRE(down->width == up->width);
    REQUIRE(down->height == up->height);
    REQUIRE(value->editor()->x == 0.0f);
    REQUIRE(value->editor()->width == Approx(157.0f));
    REQUIRE(value->editor()->height == Approx(36.0f));
}

TEST_CASE("spin box widens its implicit width for long values like Qt")
{
    runtime host_runtime;
    scene view{600, 100};
    auto palette = light_theme();
    palette.control_font_size = 30;
    view.theme = palette;
    auto value = view.content_item()->add<spin_box>();
    value->to = 2000000000;
    const auto short_width = *value->implicit_width;
    REQUIRE(short_width == Approx(120));

    value->value = 1234567890;
    const auto indicators = *value->editor()->left_padding +
                            *value->editor()->right_padding + 22 +
                            palette.border_width;
    REQUIRE(*value->implicit_width ==
            Approx(*value->editor()->content_width + indicators));
    REQUIRE(*value->implicit_width > short_width);

    value->value = 1;
    REQUIRE(*value->implicit_width == Approx(short_width));
}

TEMPLATE_TEST_CASE("spin box grows with an editor font taller than the "
                   "theme height",
                   "", spin_box, double_spin_box)
{
    runtime host_runtime;
    scene view{600, 100};
    auto palette = light_theme();
    palette.control_font_size = 48;
    view.theme = palette;
    auto value = view.content_item()->add<TestType>();
    const auto editor = value->editor();

    // Qt: max(background, content + padding, indicators).
    REQUIRE(*editor->implicit_height > palette.control_height);
    REQUIRE(*value->implicit_height == Approx(*editor->implicit_height));

    palette.control_font_size = 14;
    view.theme = palette;
    REQUIRE(*value->implicit_height == Approx(palette.control_height));
    REQUIRE(*value->implicit_width == Approx(120));
}

TEMPLATE_TEST_CASE("spin box starts its value where a text field does", "",
                   spin_box, double_spin_box)
{
    runtime host_runtime;
    scene view{300, 100};
    auto value = view.content_item()->add<TestType>();
    const auto editor = value->editor();
    for (const auto& palette : {light_theme(), dark_theme()})
    {
        view.theme = palette;
        REQUIRE(editor->horizontal_alignment == align_left);
        REQUIRE(editor->left_padding == palette.horizontal_padding);
        REQUIRE(editor->right_padding == palette.item_spacing / 2);
    }
    // A narrow box still shows its value.
    value->width = 80;
    value->value = 10;
    REQUIRE(*editor->content_width <=
            *editor->width - *editor->left_padding - *editor->right_padding);
}

TEST_CASE("Each half of the spin box column steps its own way")
{
    runtime host_runtime;
    scene view{300, 100};
    auto value = view.content_item()->add<spin_box>();
    value->value = 10;
    const auto click = [&](const button& target, float y) {
        const auto [left, top] = target.map_to_scene(*target.width / 2, y);
        for (const auto type :
             {pointer_event_type::press, pointer_event_type::release})
        {
            pointer_event event;
            event.type = type;
            event.position = {left, top};
            event.button = mouse_button::left;
            event.buttons = type == pointer_event_type::press
                                ? mouse_buttons::left
                                : mouse_buttons::none;
            view.send_pointer_event(event);
        }
    };
    const auto up = value->increase_button();
    const auto down = value->decrease_button();
    click(*up, *up->height - 1);
    REQUIRE(*value->value == 11);
    click(*down, 1);
    click(*down, *down->height - 1);
    REQUIRE(*value->value == 9);
}

TEST_CASE("spin box step symbols do not depend on font glyphs")
{
    trackable<spin_box> value;

    REQUIRE(value->increase_button()->text->empty());
    REQUIRE(value->decrease_button()->text->empty());
}

TEST_CASE("spin box follows descending ranges when stepping and wrapping")
{
    trackable<spin_box> value;
    value->from = 100;
    value->to = 0;
    value->step_size = 10;
    value->value = 100;

    REQUIRE(value->increase_button()->enabled);
    REQUIRE_FALSE(value->decrease_button()->enabled);
    value->increase();
    REQUIRE(value->value == 90);
    value->decrease();
    REQUIRE(value->value == 100);

    value->value = 0;
    REQUIRE_FALSE(value->increase_button()->enabled);
    REQUIRE(value->decrease_button()->enabled);
    value->wrap = true;
    REQUIRE(value->increase_button()->enabled);
    value->increase();
    REQUIRE(value->value == 100);
    value->decrease();
    REQUIRE(value->value == 0);

    value->from = 0;
    value->to = 100;
    value->value = 0;
    value->increase();
    REQUIRE(value->value == 10);
}

TEMPLATE_TEST_CASE(
    "spin box distinguishes user gestures from public method calls",
    "[spin-box]", spin_box, double_spin_box)
{
    runtime host_runtime;
    scene view{300, 100};
    auto value = view.content_item()->add<TestType>();
    value->wheel_enabled = true;
    value->width = 180;
    value->from = 0;
    value->to = 10;
    value->value = 5;
    int modifications = 0;
    value->value_modified += [&] { ++modifications; };

    value->increase();
    REQUIRE(*value->value == 6);
    value->decrease();
    REQUIRE(*value->value == 5);
    REQUIRE(modifications == 0);

    value->editor()->force_active_focus();
    key_event up;
    up.key = key_code::up;
    view.send_key_event(up);
    REQUIRE(up.accepted);
    REQUIRE(*value->value == 6);
    REQUIRE(modifications == 1);

    auto button = value->increase_button();
    const auto position =
        button->map_to_scene(*button->width / 2, *button->height / 2);
    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {position.first, position.second};
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    view.send_pointer_event(press);
    pointer_event release = press;
    release.type = pointer_event_type::release;
    release.buttons = mouse_buttons::none;
    release.accepted = false;
    view.send_pointer_event(release);
    REQUIRE(*value->value == 7);
    REQUIRE(modifications == 2);

    wheel_event wheel;
    wheel.position = {90, 18};
    wheel.angle_delta.y = 1;
    view.send_wheel_event(wheel);
    REQUIRE(wheel.accepted);
    REQUIRE(*value->value == 8);
    REQUIRE(modifications == 3);

    REQUIRE(
        view.perform_accessibility_action(*value, accessible_action::increase));
    REQUIRE(*value->value == 9);
    REQUIRE(modifications == 4);

    value->decrease();
    REQUIRE(*value->value == 8);
    REQUIRE(modifications == 4);

    value->editable = true;
    value->editor()->force_active_focus();
    key_event select;
    select.key = key_code::a;
    select.modifiers = key_modifiers::control;
    view.send_key_event(select);
    text_input_event text;
    text.text = "4";
    view.send_text_input_event(text);
    key_event commit;
    commit.key = key_code::return_key;
    view.send_key_event(commit);
    REQUIRE(*value->value == 4);
    REQUIRE(modifications == 5);
}

TEST_CASE("spin box ignores the wheel unless wheel_enabled like Qt")
{
    runtime host_runtime;
    scene view{300, 100};
    auto value = view.content_item()->add<spin_box>();
    value->width = 180;
    value->value = 5;
    event wheel{};
    wheel.type = event_type::wheel;
    wheel.wheel.position = {90, 18};
    wheel.wheel.angle_delta = {0, 1};
    view.send_event(wheel);
    REQUIRE(*value->value == 5);
    REQUIRE_FALSE(wheel.wheel.accepted);
}

TEST_CASE("holding a spin box indicator repeats like Qt")
{
    runtime host_runtime;
    scene view{300, 100};
    auto value = view.content_item()->add<spin_box>();
    value->width = 180;
    value->to = 100;
    int modified = 0;
    value->value_modified += [&] { ++modified; };
    const point plus{170, *value->height / 4};
    const auto pointer = [&](pointer_event_type type) {
        event ev{};
        ev.type = event_type::pointer;
        ev.pointer.type = type;
        ev.pointer.position = plus;
        ev.pointer.button = mouse_button::left;
        ev.pointer.buttons = type == pointer_event_type::press
                                 ? mouse_buttons::left
                                 : mouse_buttons::none;
        view.send_event(ev);
    };
    const auto hold = [&](int milliseconds) {
        pointer(pointer_event_type::press);
        for (int elapsed = 0; elapsed < milliseconds; elapsed += 10)
        {
            host_runtime.advance(std::chrono::milliseconds{10});
        }
        pointer(pointer_event_type::release);
    };

    hold(1050);
    REQUIRE(*value->value == 7);
    REQUIRE(modified == 7);
    hold(50);
    REQUIRE(*value->value == 8);
    hold(350);
    REQUIRE(*value->value == 8);
}

TEST_CASE("editable spin box validates and commits typed text like Qt")
{
    runtime host_runtime;
    scene view{300, 100};
    auto value = view.content_item()->add<spin_box>();
    value->width = 180;
    value->from = -20;
    value->to = 100;
    value->value = 5;
    value->editable = true;
    auto other = view.content_item()->add<item>();
    int modified = 0;
    value->value_modified += [&] { ++modified; };
    auto editor = value->editor();
    const auto type = [&](const char* text) {
        text_input_event ev{text};
        view.send_text_input_event(ev);
    };

    value->force_active_focus();
    editor->select_all();
    type("x");
    REQUIRE(*editor->text == "5");
    editor->select_all();
    type("-");
    type("3");
    REQUIRE(*value->value == 5);
    other->force_active_focus();
    REQUIRE(*value->value == -3);
    REQUIRE(modified == 1);

    value->force_active_focus();
    editor->select_all();
    type("-");
    other->force_active_focus();
    REQUIRE(*value->value == 0);
    REQUIRE(*editor->text == "0");

    value->force_active_focus();
    editor->select_all();
    type("9");
    type("9");
    type("9");
    key_event enter{key_code::return_key};
    view.send_key_event(enter);
    REQUIRE(*value->value == 100);
    REQUIRE(*editor->text == "100");
}

TEMPLATE_TEST_CASE("spin box keeps a value binding when it clamps or steps",
                   "[spin-box]", spin_box, double_spin_box)
{
    runtime host_runtime;
    scene view{300, 100};
    property<int> source{80};
    auto value = view.content_item()->add<TestType>();
    value->width = 180;
    value->from = 0;
    value->to = 50;
    using value_type = std::remove_cvref_t<decltype(*value->value)>;
    value->value = BIND((source, number), static_cast<value_type>(number));
    REQUIRE(*value->value == 50);
    source = 10;
    REQUIRE(*value->value == 10);

    // Like QQuickSpinBox::setTo, a narrower range clamps the current value
    // only; widening it again does not restore the source.
    source = 30;
    value->to = 5;
    REQUIRE(*value->value == 5);
    value->to = 50;
    REQUIRE(*value->value == 5);
    source = 20;
    REQUIRE(*value->value == 20);

    value->editor()->force_active_focus();
    key_event up;
    up.key = key_code::up;
    view.send_key_event(up);
    REQUIRE(*value->value == 21);
    source = 7;
    REQUIRE(*value->value == 7);

    value->increase();
    REQUIRE(*value->value == 8);
    source = 3;
    REQUIRE(*value->value == 3);
}
