#include <circle/controls/tab_bar.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("tab bar selects its first tab and synchronizes checks")
{
    tab_bar bar;
    auto first = bar.add_tab("General");
    auto second = bar.add_tab("Advanced");

    REQUIRE(*bar.count == 2);
    REQUIRE(bar.current_index == 0);
    REQUIRE(first->checked);
    REQUIRE_FALSE(second->checked);
    REQUIRE(second->x >= first->width);

    bar.current_index = 1;
    REQUIRE_FALSE(first->checked);
    REQUIRE(second->checked);
}

TEST_CASE("tab activation publishes selected index")
{
    tab_bar bar;
    bar.add_tab("One");
    auto second = bar.add_tab("Two");
    int activated = -1;
    bar.activated += [&](int index) { activated = index; };

    second->clicked();
    REQUIRE(bar.current_index == 1);
    REQUIRE(activated == 1);
}

TEST_CASE("tab keyboard navigation wraps and skips disabled tabs")
{
    tab_bar bar;
    auto first = bar.add_tab("One");
    auto disabled = bar.add_tab("Two");
    auto third = bar.add_tab("Three");
    disabled->enabled = false;
    first->focus = true;

    key_event right{key_code::right, SDL_SCANCODE_RIGHT, key_modifiers::none,
                    false,
                    false};
    bar.key_pressed(right);
    REQUIRE(bar.current_index == 2);
    REQUIRE(third->focus);

    bar.key_pressed(right);
    REQUIRE(bar.current_index == 0);
    REQUIRE(first->focus);
}

TEST_CASE("tab bar repairs invalid indices")
{
    tab_bar bar;
    bar.add_tab("One");
    bar.add_tab("Two");
    bar.current_index = 99;
    REQUIRE(bar.current_index == 1);
    bar.current_index = -4;
    REQUIRE(bar.current_index == 0);
}

TEST_CASE("tab bar shares its width equally and keeps explicit tab widths")
{
    tab_bar bar;
    bar.spacing = 0;
    auto first = bar.add_tab("A");
    auto second = bar.add_tab("A much longer tab");
    auto third = bar.add_tab("C");
    REQUIRE(*bar.implicit_width ==
            Approx(*first->implicit_width + *second->implicit_width +
                   *third->implicit_width));

    bar.width = 300;
    REQUIRE(*first->width == Approx(100));
    REQUIRE(*second->width == Approx(100));
    REQUIRE(*third->x == Approx(200));

    first->width = 60;
    REQUIRE(*first->width == Approx(60));
    REQUIRE(*second->width == Approx(120));
    REQUIRE(*third->x == Approx(180));

    bar.add_tab("D");
    REQUIRE(*first->width == Approx(60));
    REQUIRE(*second->width == Approx(80));
}
