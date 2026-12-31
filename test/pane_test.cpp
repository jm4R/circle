#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <chrono>

using namespace circle;
using namespace std::chrono_literals;

namespace {
tracking_ptr<item> box(pane& parent, unit width, unit height)
{
    auto result = parent.add<item>();
    result->implicit_width = width;
    result->implicit_height = height;
    return result;
}
} // namespace

// Sizes measured with Qt Quick Controls 6.10, Basic style.
TEMPLATE_TEST_CASE("pane and frame take their size from a single child", "",
                   pane, frame, group_box)
{
    runtime host_runtime;
    scene view{host_runtime, 300, 300};
    auto panel = view.content_item()->add<TestType>();
    REQUIRE(*panel->implicit_width == 24);
    REQUIRE(*panel->implicit_height == 24);
    auto child = box(*panel, 50, 30);
    REQUIRE(*panel->width == 74);
    REQUIRE(*panel->height == 54);
    child->implicit_width = 60;
    REQUIRE(*panel->width == 84);
    box(*panel, 80, 10);
    REQUIRE(*panel->width == 24);

    panel->width = 200;
    panel->height = 100;
    panel->padding = 5;
    panel->left_padding = 20;
    const auto& content = *panel->content_item();
    REQUIRE(*content.x == 20);
    REQUIRE(*content.y == 5);
    REQUIRE(*content.width == 175);
    REQUIRE(*content.height == 90);
    REQUIRE(*panel->implicit_width == 25);
    REQUIRE(*panel->implicit_height == 10);
}

TEST_CASE("pane padding follows the theme until assigned")
{
    runtime host_runtime;
    scene view{host_runtime, 300, 300};
    auto panel = view.content_item()->add<pane>();
    auto wide = light_theme();
    wide.horizontal_padding = 30;
    view.theme = wide;
    REQUIRE(*panel->implicit_width == 60);
    panel->padding = 1;
    view.theme = light_theme();
    REQUIRE(*panel->implicit_width == 2);
}

TEST_CASE("pane keeps clicks from the items below it")
{
    runtime host_runtime;
    scene view{host_runtime, 100, 100};
    int clicks{};
    auto below = view.content_item()->add<mouse_area>();
    below->width = below->height = 100;
    below->clicked += [&](mouse_event&) { ++clicks; };
    auto panel = view.content_item()->add<pane>();
    panel->width = panel->height = 50;
    auto inside = panel->add<button>();
    int inside_clicks{};
    inside->clicked += [&] { ++inside_clicks; };
    const auto click = [&](float x, float y) {
        pointer_event pointer;
        pointer.position = {x, y};
        pointer.button = mouse_button::left;
        pointer.type = pointer_event_type::press;
        pointer.buttons = mouse_buttons::left;
        view.send_pointer_event(pointer);
        pointer.type = pointer_event_type::release;
        pointer.buttons = mouse_buttons::none;
        view.send_pointer_event(pointer);
    };
    click(5, 5);
    REQUIRE(clicks == 0);
    click(20, 20);
    REQUIRE(inside_clicks == 1);
    click(80, 80);
    REQUIRE(clicks == 1);
}

TEST_CASE("busy_indicator needs frames only while it turns")
{
    runtime host_runtime;
    scene view{host_runtime, 100, 100};
    auto busy = view.content_item()->add<busy_indicator>();
    REQUIRE(*busy->implicit_width == 60);
    REQUIRE(*busy->implicit_height == 60);
    const auto idle = [&] { return !host_runtime.state().next_timer; };
    REQUIRE_FALSE(idle());
    busy->running = false;
    REQUIRE(idle());
    REQUIRE(*busy->visible);
    busy->running = true;
    host_runtime.advance(100ms);
    REQUIRE_FALSE(idle());
    busy->visible = false;
    REQUIRE(idle());
    busy->visible = true;
    REQUIRE_FALSE(idle());
    auto calm = light_theme();
    calm.animations_enabled = false;
    view.theme = calm;
    REQUIRE(idle());
}

TEST_CASE("pane is a focus scope and lets the wheel through")
{
    runtime host_runtime;
    scene view{host_runtime, 100, 100};
    auto panel = view.content_item()->add<frame>();
    panel->width = panel->height = 50;
    auto field = panel->add<text_input>();
    field->focus = true;
    REQUIRE(*field->focus);
    REQUIRE_FALSE(*field->active_focus);
    panel->focus = true;
    REQUIRE(*field->active_focus);
    wheel_event wheel;
    wheel.position = {5, 5};
    wheel.angle_delta = {0, 1};
    view.send_wheel_event(wheel);
    REQUIRE_FALSE(wheel.accepted);
}
