#include <circle/controls/menu.hpp>
#include <circle/controls/tool_tip.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <algorithm>
#include <cstdint>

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
    const auto press = [&](key_code key) {
        key_event ev{key, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        value.key_pressed(ev);
        return ev.accepted;
    };

    REQUIRE(press(key_code::down));
    REQUIRE(first->focus);
    REQUIRE(press(key_code::down));
    REQUIRE_FALSE(first->focus);
    REQUIRE(third->focus);
}

TEST_CASE("menu opens without a current item and arrows stop at the ends")
{
    menu value;
    auto first = value.add_item("First");
    auto second = value.add_item("Second");
    value.open();
    REQUIRE_FALSE(first->focus);
    REQUIRE_FALSE(second->focus);

    const auto press = [&](key_code key) {
        key_event ev{key, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        value.key_pressed(ev);
    };
    press(key_code::up);
    REQUIRE_FALSE(first->focus);
    REQUIRE_FALSE(second->focus);
    press(key_code::down);
    press(key_code::down);
    press(key_code::down);
    REQUIRE(second->focus);
    REQUIRE_FALSE(first->focus);
    press(key_code::up);
    press(key_code::up);
    REQUIRE(first->focus);
    REQUIRE_FALSE(second->focus);

    value.close();
    value.open();
    REQUIRE_FALSE(first->focus);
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

TEST_CASE("Menu item right-aligns its shortcut and reserves room for it")
{
    runtime host_runtime;
    scene view{300, 32};
    auto entry = view.content_item->add<menu_item>();
    entry->text = "Duplicate the selection";
    const unit without_shortcut = *entry->implicit_width;
    entry->shortcut = "Ctrl+X";
    const auto palette = light_theme();
    REQUIRE(*entry->implicit_width >=
            without_shortcut + 2 * palette.horizontal_padding);
    entry->width = 300;
    entry->height = 32;

    raster_target target{300, 32, 1};
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    int rightmost = -1;
    for (int y = 0; y < 32; ++y)
    {
        for (int x = 0; x < 300; ++x)
        {
            const auto* pixel =
                static_cast<const std::uint8_t*>(target.pixels()) +
                y * target.row_bytes() + x * 4;
            if (pixel[3] > 0)
            {
                rightmost = std::max(rightmost, x);
            }
        }
    }
    const int right_edge = 300 - static_cast<int>(palette.horizontal_padding);
    REQUIRE(rightmost <= right_edge);
    REQUIRE(rightmost >= right_edge - 3);
}

TEST_CASE("MenuItem paints a font independent check indicator")
{
    runtime host_runtime;
    scene view{80, 32};
    auto entry = view.content_item->add<menu_item>();
    entry->width = 80;
    entry->height = 32;
    entry->checkable = true;
    entry->checked = true;
    raster_target target{80, 32, 1};
    const auto alpha = [&](int x, int y) {
        const auto* pixel = static_cast<const std::uint8_t*>(target.pixels()) +
                            y * target.row_bytes() + x * 4;
        return pixel[3];
    };
    const auto render = [&] {
        REQUIRE(view.render(target, {render_background::transparent}) ==
                render_result::rendered);
    };
    render();
    REQUIRE(alpha(14, 17) > 150);
    REQUIRE(alpha(16, 19) > 150);
    REQUIRE(alpha(20, 15) > 150);
    REQUIRE(alpha(22, 13) > 150);
    REQUIRE(alpha(13, 12) == 0);
    REQUIRE(alpha(22, 21) == 0);

    entry->checked = false;
    render();
    REQUIRE(alpha(16, 19) == 0);
    entry->checked = true;
    entry->enabled = false;
    entry->opacity = 0.5f;
    render();
    REQUIRE(alpha(16, 19) >= 80);
    REQUIRE(alpha(16, 19) <= 135);
}
