#include <circle/controls/popup.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("popup open and close keep visibility and signals in sync")
{
    popup value;
    REQUIRE_FALSE(value.opened);
    REQUIRE_FALSE(value.visible);

    int opened = 0;
    int closed = 0;
    value.opened.value_changed() += [&](bool now_opened) {
        if (now_opened)
            ++opened;
    };
    value.closed += [&] { ++closed; };

    value.open_at(12, 34);
    REQUIRE(value.opened);
    REQUIRE(value.visible);
    REQUIRE(value.x == 12.0f);
    REQUIRE(value.y == 34.0f);
    REQUIRE(opened == 1);

    value.close();
    REQUIRE_FALSE(value.opened);
    REQUIRE_FALSE(value.visible);
    REQUIRE(closed == 1);
}

TEST_CASE("popup closes on escape when enabled")
{
    popup value;
    value.open();

    key_event ev{key_code::escape, SDL_SCANCODE_ESCAPE, key_modifiers::none,
                 false,
                 false};
    value.key_pressed(ev);

    REQUIRE(ev.accepted);
    REQUIRE_FALSE(value.opened);
}

TEST_CASE("popup can ignore escape")
{
    popup value;
    value.close_on_escape = false;
    value.open();

    key_event ev{key_code::escape, SDL_SCANCODE_ESCAPE, key_modifiers::none,
                 false,
                 false};
    value.key_pressed(ev);

    REQUIRE_FALSE(ev.accepted);
    REQUIRE(value.opened);
}

TEST_CASE("popup can be positioned below an anchor")
{
    auto root = make_ptr<item>();
    root->x = 5;
    root->y = 7;
    auto anchor = make_ptr<item>();
    anchor->x = 20;
    anchor->y = 30;
    anchor->height = 10;
    root->add(anchor);

    popup value;
    value.open_below(*anchor, 2);

    REQUIRE(value.x == 25.0f);
    REQUIRE(value.y == 49.0f);
    REQUIRE(value.opened);
}
