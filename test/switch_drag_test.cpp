#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <chrono>
#include <string>

using namespace circle;
using namespace std::chrono_literals;

// Measured with Qt Quick Controls 6.10.

namespace {

struct fixture
{
    runtime host_runtime;
    scene view{host_runtime, 400, 300};
    tracking_ptr<switch_control> toggle{
        view.content_item()->add<switch_control>()};
    std::string events;
    // Width of the track of the default theme.
    unit track{light_theme().indicator_size * 1.75f};

    fixture()
    {
        toggle->text = "abc";
        toggle->toggled += [this] { events += "t"; };
        toggle->released += [this] { events += "r"; };
        toggle->clicked += [this] { events += "c"; };
        toggle->canceled += [this] { events += "x"; };
    }

    void send(pointer_event_type type, float x, float y = 10)
    {
        pointer_event event;
        event.type = type;
        event.position = {x, y};
        event.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        event.buttons = type == pointer_event_type::release
                            ? mouse_buttons::none
                            : mouse_buttons::left;
        view.send_pointer_event(event);
    }
    std::string take_events() { return std::exchange(events, {}); }
};

using type = pointer_event_type;

} // namespace

TEST_CASE("switch_control follows a drag of its handle")
{
    fixture test;
    auto& toggle = *test.toggle;
    test.send(type::press, 2);
    test.send(type::move, 8);
    REQUIRE(*toggle.position == 0);
    test.send(type::move, test.track * 0.6f);
    REQUIRE(*toggle.position == Approx(0.6f));
    REQUIRE_FALSE(*toggle.checked);
    test.send(type::release, test.track * 0.6f);
    REQUIRE(*toggle.checked);
    REQUIRE(*toggle.position == 1);
    REQUIRE(test.take_events() == "trc");

    // Not far enough to switch, although it is a click.
    test.send(type::press, 30);
    test.send(type::move, 10);
    test.send(type::move, test.track * 0.7f);
    REQUIRE(*toggle.position == Approx(0.7f));
    test.send(type::release, test.track * 0.7f);
    REQUIRE(*toggle.checked);
    REQUIRE(*toggle.position == 1);
    REQUIRE(test.take_events() == "rc");

    test.send(type::press, 30);
    test.send(type::move, -50);
    REQUIRE(*toggle.pressed);
    REQUIRE(*toggle.position == 0);
    test.send(type::release, -50);
    REQUIRE_FALSE(*toggle.checked);
    REQUIRE(test.take_events() == "trc");

    test.send(type::press, 5);
    test.send(type::release, 5);
    REQUIRE(*toggle.checked);
    REQUIRE(test.take_events() == "trc");
}

TEST_CASE("switch_control returns to its state after a canceled drag")
{
    fixture test;
    test.send(type::press, 2);
    test.send(type::move, 25);
    REQUIRE(*test.toggle->position > 0.5f);
    test.view.cancel_pointer_sequence();
    REQUIRE(*test.toggle->position == 0);
    REQUIRE_FALSE(*test.toggle->checked);
    REQUIRE(test.take_events() == "x");
}

TEST_CASE("the wheel moves a flickable for a moment and activates its bar")
{
    runtime host_runtime;
    scene view{host_runtime, 100, 100};
    auto area = view.content_item()->add<scroll_area>();
    area->width = area->height = 100;
    auto content = area->add<item>();
    content->width = 50;
    content->height = 1000;
    view.content_item()->polish_tree();
    const auto flick = area->flickable_item();
    const auto bar = area->vertical_scroll_bar();
    std::string events;
    flick->movement_started += [&] { events += "s"; };
    flick->movement_ended += [&] { events += "e"; };
    const auto turn = [&](float steps) {
        wheel_event wheel;
        wheel.position = {20, 20};
        wheel.angle_delta = {0, steps};
        view.send_wheel_event(wheel);
    };
    turn(1);
    REQUIRE(events.empty());
    turn(-1);
    REQUIRE(*flick->content_y > 0);
    REQUIRE(*flick->moving);
    REQUIRE(*bar->active);
    host_runtime.advance(200ms);
    turn(-1);
    host_runtime.advance(200ms);
    REQUIRE(*flick->moving);
    host_runtime.advance(100ms);
    REQUIRE_FALSE(*flick->moving);
    REQUIRE_FALSE(*bar->active);
    REQUIRE(events == "se");
}
