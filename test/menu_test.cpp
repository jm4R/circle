#include <circle/controls/menu.hpp>
#include <circle/controls/tool_tip.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("menu lays out items and follows their widest implicit size")
{
    menu value;
    auto first = value.add_item("Open");
    auto second = value.add_item("A much longer command");

    REQUIRE(value.count() == 2);
    REQUIRE(value.item_at(0) == first);
    REQUIRE(value.item_at(1) == second);
    REQUIRE(value.item_at(2) == nullptr);
    REQUIRE(second->y == light_theme().popup_item_height);
    REQUIRE(value.height == light_theme().popup_item_height * 2);
    REQUIRE(value.width >= second->implicit_width);
}

TEST_CASE("menu item publishes activation and closes its menu")
{
    menu value;
    value.add_item("Open");
    auto save = value.add_item("Save");
    int triggers = 0;
    save->triggered += [&] { ++triggers; };

    value.open();
    save->clicked();

    REQUIRE(triggers == 1);
    REQUIRE_FALSE(value.opened);
}

TEST_CASE("menu keyboard navigation skips disabled entries")
{
    menu value;
    auto first = value.add_item("First");
    auto disabled = value.add_item("Disabled");
    auto third = value.add_item("Third");
    disabled->enabled = false;
    value.open();
    REQUIRE(first->focus);

    key_event down{key_code::down, SDL_SCANCODE_DOWN, key_modifiers::none, false,
                   false};
    value.key_pressed(down);

    REQUIRE(down.accepted);
    REQUIRE_FALSE(first->focus);
    REQUIRE(third->focus);
}

TEST_CASE("tool tip can show immediately without taking mouse input")
{
    tool_tip tip;
    REQUIRE(tip.delay == 0);
    REQUIRE(tip.timeout == -1);
    tip.delay = 0;
    tip.show_at("Helpful text", 10, 20);

    REQUIRE(tip.opened);
    REQUIRE(tip.visible);
    REQUIRE_FALSE(tip.is_mouse_target());
    REQUIRE(tip.width > 32);

    tip.hide();
    REQUIRE_FALSE(tip.opened);
}

TEST_CASE("tool tip show uses QML timeout semantics")
{
    tool_tip tip;
    tip.x = 12;
    tip.y = 34;

    tip.show("Immediate", 250);

    REQUIRE(tip.text == "Immediate");
    REQUIRE(tip.timeout == 250);
    REQUIRE(tip.opened);
    REQUIRE(tip.x == Approx(12.0f));
    REQUIRE(tip.y == Approx(34.0f));
}
