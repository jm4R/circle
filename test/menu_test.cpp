#include <circle/controls/menu.hpp>
#include <circle/controls/tool_tip.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("MenuItem detaches and can restore its default arrow")
{
    auto row = make_ptr<menu_item>();
    auto original = *row->arrow;
    auto custom = make_ptr<item>();
    row->arrow = item::tracking_from(custom.get());
    REQUIRE(original);
    CHECK_FALSE(original->parent());
    CHECK(custom->parent() == row.get());

    row->arrow = original;
    CHECK_FALSE(custom->parent());
    CHECK(original->parent() == row.get());
    row->arrow = item::tracking_from(custom.get());
    row.reset();
    CHECK_FALSE(original);
    CHECK_FALSE(custom->parent());
}

TEST_CASE("menu stacks its items and keeps the default width")
{
    trackable<menu> value;
    value->count.value_changed() += [&] {
        auto row = value->menu_item_at(*value->count - 1);
        REQUIRE(row);
        REQUIRE(row->menu.get().get() == value.get());
    };
    auto first = value->add_item("Open");
    auto second = value->add_item("A much longer command");

    REQUIRE(value->count == 2);
    REQUIRE(value->menu_item_at(0) == first);
    REQUIRE(value->menu_item_at(1) == second);
    REQUIRE(value->menu_item_at(2) == nullptr);
    REQUIRE(second->y == light_theme().popup_item_height);
    REQUIRE(value->height == light_theme().popup_item_height * 2);
    REQUIRE(value->width == 200);

    second->text = std::string(80, 'm');
    REQUIRE(*second->implicit_width > 200);
    REQUIRE(value->width == 200);
    REQUIRE(second->width == 200);
    value->width = 400;
    REQUIRE(first->width == 400);
    REQUIRE(second->width == 400);
}

TEST_CASE("menu grows only for the shortcuts of long items")
{
    runtime host_runtime;
    trackable<menu> value;
    auto cut = value->add_item("Cut");
    cut->shortcut = "Ctrl+X";
    REQUIRE(value->width == 200);

    auto wide = value->add_item(std::string(80, 'm'));
    const unit without_shortcut = *wide->implicit_width;
    wide->shortcut = "Ctrl+Shift+S";
    const unit column = *wide->implicit_width - without_shortcut;
    REQUIRE(column > 0);
    REQUIRE(*value->width == Approx(200 + column));
    REQUIRE(cut->width == value->width);
    wide->shortcut = "";
    REQUIRE(value->width == 200);
}

TEST_CASE("menu takes its default width from the theme")
{
    runtime host_runtime;
    scene view{600, 400};
    trackable<menu> value;
    value->set_parent(item::tracking_from(view.content_item().get()));
    auto row = value->add_item("Open");
    value->open();
    REQUIRE(value->width == 200);

    auto palette = light_theme();
    palette.menu_width = 260;
    REQUIRE(palette != light_theme());
    view.theme = palette;
    CHECK(value->width == 260);
    CHECK(row->width == 260);

    palette.menu_width = 150;
    view.theme = palette;
    CHECK(value->width == 150);
    CHECK(row->width == 150);

    value->width = 300;
    palette.menu_width = 260;
    view.theme = palette;
    CHECK(value->width == 300);
}

TEST_CASE("menu padding insets its items")
{
    runtime host_runtime;
    trackable<menu> value;
    auto row = value->add_item("Open");
    value->padding = 10;
    REQUIRE(value->width == 200);
    REQUIRE(row->width == 180);
    REQUIRE(*value->height == *row->implicit_height + 20);
}

TEST_CASE("menu rows keep their implicit heights")
{
    runtime host_runtime;
    trackable<menu> value;
    auto first = value->add_item("Open\nrecent file");
    auto second = value->add_item("Save");
    const auto one_line = light_theme().popup_item_height;

    // Qt: the menu's ListView stacks items at their implicit heights.
    REQUIRE(*first->implicit_height > one_line);
    REQUIRE(*first->height == Approx(*first->implicit_height));
    REQUIRE(*second->y == Approx(*first->implicit_height));
    REQUIRE(*second->height == Approx(one_line));
    REQUIRE(*value->implicit_height ==
            Approx(*first->implicit_height + one_line));

    first->text = "Open";
    REQUIRE(*first->height == Approx(one_line));
    REQUIRE(*second->y == Approx(one_line));
    REQUIRE(*value->implicit_height == Approx(one_line * 2));
}

TEST_CASE("menu item publishes activation and closes its menu")
{
    trackable<menu> value;
    value->add_item("Open");
    auto save = value->add_item("Save");
    int triggers = 0;
    save->triggered += [&] { ++triggers; };

    value->open();
    save->clicked();

    REQUIRE(triggers == 1);
    REQUIRE_FALSE(value->opened);
}

TEST_CASE("menu keyboard navigation skips disabled entries")
{
    trackable<menu> value;
    auto first = value->add_item("First");
    auto disabled = value->add_item("Disabled");
    auto third = value->add_item("Third");
    disabled->enabled = false;
    value->open();
    const auto press = [&](key_code key) {
        key_event ev{key, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        value->key_pressed(ev);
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
    trackable<menu> value;
    auto first = value->add_item("First");
    auto second = value->add_item("Second");
    value->open();
    REQUIRE_FALSE(first->focus);
    REQUIRE_FALSE(second->focus);

    const auto press = [&](key_code key) {
        key_event ev{key, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        value->key_pressed(ev);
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

    value->close();
    value->open();
    REQUIRE_FALSE(first->focus);
}

TEST_CASE("menu keeps a current index binding while it navigates")
{
    trackable<menu> value;
    value->add_item("First");
    value->add_item("Second");
    value->add_item("Third");
    property<int> source{-1};
    value->current_index = BIND_EQ(source);
    value->open();
    const auto press = [&](key_code key) {
        key_event ev{key, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        value->key_pressed(ev);
    };

    press(key_code::down);
    press(key_code::down);
    REQUIRE(value->current_index == 1);
    source = 2;
    REQUIRE(value->current_index == 2);
}

TEST_CASE("cascading menu resets its current index when it closes")
{
    trackable<menu> value;
    value->add_item("First");
    value->add_item("Second");
    const bool cascading = GENERATE(true, false);
    value->cascade = cascading;
    value->open();
    key_event down{key_code::down, SDL_SCANCODE_UNKNOWN, key_modifiers::none,
                   false, false};
    value->key_pressed(down);
    REQUIRE(value->current_index == 0);

    // QQuickMenu::itemChange clears it only for a cascading menu.
    value->close();
    REQUIRE(value->current_index == (cascading ? -1 : 0));
}

TEST_CASE("tool tip can show immediately without taking mouse input")
{
    trackable<tool_tip> tip;
    REQUIRE(tip->delay == 0);
    REQUIRE(tip->timeout == -1);
    tip->delay = 0;
    tip->show_at("Helpful text", 10, 20);

    REQUIRE(tip->opened);
    REQUIRE(tip->visible);
    REQUIRE(tip->width > 32);

    tip->hide();
    REQUIRE_FALSE(tip->opened);
}

TEST_CASE("tool tip show uses QML timeout semantics")
{
    trackable<tool_tip> tip;
    tip->x = 12;
    tip->y = 34;

    tip->show("Immediate", 250);

    REQUIRE(tip->text == "Immediate");
    REQUIRE(tip->timeout == 250);
    REQUIRE(tip->opened);
    REQUIRE(tip->x == Approx(12.0f));
    REQUIRE(tip->y == Approx(34.0f));
}

TEST_CASE("Menu item right-aligns its shortcut and reserves room for it")
{
    runtime host_runtime;
    scene view{300, 32};
    auto entry = view.content_item()->add<menu_item>();
    entry->text = "Duplicate the current selection now";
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

TEST_CASE("MenuItem aligns every line of a multi-line text left")
{
    runtime host_runtime;
    scene view{200, 60};
    auto entry = view.content_item()->add<menu_item>();
    entry->text = "ab\nabcdefghij";
    entry->width = 200;
    entry->height = *entry->implicit_height;
    raster_target target{200, 60, 1};
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    const auto first_ink = [&](int top, int bottom) {
        for (int x = 0; x < 200; ++x)
        {
            for (int y = top; y < bottom; ++y)
            {
                const auto* pixel =
                    static_cast<const std::uint8_t*>(target.pixels()) +
                    y * target.row_bytes() + x * 4;
                if (pixel[3] > 100)
                {
                    return x;
                }
            }
        }
        return -1;
    };
    const int middle = static_cast<int>(*entry->height / 2);
    const int first_line = first_ink(0, middle);
    const int second_line = first_ink(middle, static_cast<int>(*entry->height));

    // Qt: MenuItem's IconLabel is left-aligned, so its lines are too.
    REQUIRE(first_line >= 0);
    REQUIRE(std::abs(first_line - second_line) <= 1);
}

TEST_CASE("MenuItem paints a font independent check indicator")
{
    runtime host_runtime;
    scene view{80, 32};
    auto entry = view.content_item()->add<menu_item>();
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

TEST_CASE("menu stores submenus at item indices and observes their lifetime",
          "[submenu]")
{
    trackable<menu> root;
    property<int> count = BIND_EQ(root->count);
    auto leading = root->add_item("Before");
    auto sort = make_ptr<menu>();
    sort->title = "Sort by";
    root->add_menu(sort);
    auto recent = make_ptr<menu>();
    recent->title = "Recent";
    root->insert_menu(0, recent);

    REQUIRE(*count == 3);
    REQUIRE(root->menu_item_at(1) == leading);
    REQUIRE(leading->menu.get().get() == root.get());
    REQUIRE_FALSE(leading->sub_menu.get());
    REQUIRE_FALSE(detail::explicitly_visible(**leading->arrow));
    REQUIRE_FALSE(root->menu_at(1));
    REQUIRE(root->menu_at(2) == sort);
    auto row = root->menu_item_at(2);
    REQUIRE(*row->sub_menu == sort);
    REQUIRE(detail::explicitly_visible(**row->arrow));
    REQUIRE(row->text == "Sort by");
    sort->title = "Sort";
    REQUIRE(row->text == "Sort");

    REQUIRE_FALSE(root->take_menu(1));
    REQUIRE(root->take_menu(2) == sort);
    REQUIRE_FALSE(row);
    REQUIRE(*count == 2);
    REQUIRE(sort->title == "Sort");
    root->add_menu(sort);
    root->remove_menu(*sort);
    REQUIRE(*count == 2);
    REQUIRE(sort);

    recent.reset();
    REQUIRE(*count == 1);
    REQUIRE(root->menu_item_at(0) == leading);
}

TEST_CASE("Cascading submenus receive keyboard input and restore menu focus",
          "[submenu]")
{
    runtime host_runtime;
    scene view{420, 300};
    auto background = view.content_item()->add<item>();
    background->force_active_focus();
    auto root = view.content_item()->add<menu>();
    auto child = make_ptr<menu>();
    child->title = "Sort";
    child->overlap = 4;
    auto grandchild = make_ptr<menu>();
    grandchild->title = "Order";
    auto leaf = grandchild->add_item("Descending");
    int activated = 0;
    leaf->triggered += [&] { ++activated; };
    child->add_item("Unavailable")->enabled = false;
    child->add_menu(grandchild);
    root->add_menu(child);

    const auto key = [&](key_code code,
                         key_event_type type = key_event_type::press) {
        key_event ev{code};
        ev.type = type;
        view.send_key_event(ev);
        return ev.accepted;
    };
    root->open_at(306, 20);
    REQUIRE(root->current_index == -1);
    REQUIRE(key(key_code::down));
    REQUIRE(root->current_index == 0);
    REQUIRE(root->menu_item_at(0)->highlighted);
    REQUIRE(key(key_code::right));
    REQUIRE(child->opened);
    REQUIRE(root->opened);
    REQUIRE(child->parent() == root->menu_item_at(0));
    REQUIRE(child->map_to_scene(*child->width, 0).first ==
            Approx(root->map_to_scene(0, 0).first + 4));
    REQUIRE(child->current_index == 1);
    REQUIRE(child->menu_item_at(1)->active_focus);
    REQUIRE(key(key_code::right));
    REQUIRE(grandchild->opened);
    REQUIRE(leaf->active_focus);
    REQUIRE(key(key_code::left));
    REQUIRE_FALSE(grandchild->visible);
    REQUIRE(child->menu_item_at(1)->active_focus);
    REQUIRE(key(key_code::escape));
    REQUIRE_FALSE(child->visible);
    REQUIRE(root->menu_item_at(0)->active_focus);

    REQUIRE(key(key_code::right));
    REQUIRE(key(key_code::right));
    REQUIRE(key(key_code::return_key));
    key(key_code::return_key, key_event_type::release);
    REQUIRE(activated == 1);
    REQUIRE_FALSE(root->visible);
    REQUIRE_FALSE(child->visible);
    REQUIRE_FALSE(grandchild->visible);
    REQUIRE(background->active_focus);
}

TEST_CASE("menu hover and click navigate submenu hierarchies", "[submenu]")
{
    runtime host_runtime;
    scene view{500, 300};
    auto root = view.content_item()->add<menu>();
    auto first = make_ptr<menu>();
    first->title = "First";
    auto action = first->add_item("Action");
    auto second = make_ptr<menu>();
    second->title = "Second";
    second->add_item("Other action");
    root->add_menu(first);
    root->add_menu(second);

    const auto send = [&](pointer_event_type type, point p) {
        pointer_event event{};
        event.type = type;
        event.position = p;
        event.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        event.buttons = type == pointer_event_type::press ? mouse_buttons::left
                                                          : mouse_buttons::none;
        view.send_pointer_event(event);
    };
    const auto center = [](const item& row) {
        const auto [x, y] = row.map_to_scene(*row.width / 2, *row.height / 2);
        return point{x, y};
    };

    SECTION("Hover opens and switches cascading submenus")
    {
        root->open_at(20, 20);
        send(pointer_event_type::move, center(*root->menu_item_at(0)));
        REQUIRE_FALSE(first->visible);
        host_runtime.advance(std::chrono::milliseconds{300});
        REQUIRE(first->opened);
        REQUIRE(root->opened);
        send(pointer_event_type::move, center(*action));
        host_runtime.advance(std::chrono::milliseconds{300});
        REQUIRE(first->opened);
        send(pointer_event_type::move, center(*root->menu_item_at(1)));
        REQUIRE_FALSE(first->visible);
        host_runtime.advance(std::chrono::milliseconds{300});
        REQUIRE(second->opened);
        send(pointer_event_type::press, {480, 270});
        REQUIRE_FALSE(root->visible);
        REQUIRE_FALSE(second->visible);
    }

    SECTION("A non-cascading submenu replaces its parent and Left returns")
    {
        root->cascade = false;
        REQUIRE_FALSE(first->cascade);
        root->open_at(20, 20);
        const auto point = center(*root->menu_item_at(0));
        send(pointer_event_type::move, point);
        host_runtime.advance(std::chrono::milliseconds{300});
        REQUIRE_FALSE(first->visible);
        send(pointer_event_type::press, point);
        send(pointer_event_type::release, point);
        REQUIRE(first->opened);
        REQUIRE_FALSE(root->visible);
        REQUIRE(first->map_to_scene(0, 0).second ==
                Approx(root->map_to_scene(0, 0).second +
                       (*root->height - *first->height) / 2));
        key_event left{key_code::left};
        left.type = key_event_type::press;
        view.send_key_event(left);
        REQUIRE(left.accepted);
        REQUIRE_FALSE(first->visible);
        REQUIRE(root->opened);
        REQUIRE(root->current_index == 0);
        REQUIRE(root->menu_item_at(0)->active_focus);
    }
}
