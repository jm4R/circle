#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <cmath>
#include <numbers>
#include <vector>

using namespace circle;

// Measured with Qt Quick Controls 6.10.

namespace {

struct fixture
{
    runtime host_runtime;
    scene view{host_runtime, 200, 200};
    tracking_ptr<dial> knob{view.content_item()->add<dial>()};
    int moves{};

    fixture()
    {
        knob->moved += [this] { ++moves; };
    }

    void send(pointer_event_type type, point position)
    {
        pointer_event event;
        event.type = type;
        event.position = position;
        event.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        view.send_pointer_event(event);
    }
    static point at(float degrees)
    {
        const float turn = degrees * std::numbers::pi_v<float> / 180;
        return {92 + 60 * std::sin(turn), 92 - 60 * std::cos(turn)};
    }
    void press(float degrees) { send(pointer_event_type::press, at(degrees)); }
    void move(float degrees) { send(pointer_event_type::move, at(degrees)); }
    void release(float degrees)
    {
        send(pointer_event_type::release, at(degrees));
    }
    void key(key_code code)
    {
        key_event event{code};
        view.send_key_event(event);
        REQUIRE(event.accepted);
    }
    auto value() const { return Approx(*knob->value).margin(0.001); }
};

} // namespace

TEST_CASE("dial turns towards the pointer")
{
    fixture test;
    REQUIRE(*test.knob->implicit_width == 184);
    REQUIRE(*test.knob->angle == -140);
    test.knob->value = 0.5f;
    REQUIRE(*test.knob->angle == 0);
    test.knob->value = 0;
    test.press(-90);
    REQUIRE(0.179 == test.value());
    REQUIRE(*test.knob->pressed);
    test.move(0);
    REQUIRE(0.5 == test.value());
    test.move(90);
    REQUIRE(0.821 == test.value());
    test.move(150);
    REQUIRE(*test.knob->value == 1);
    REQUIRE(test.moves == 4);
    // It stops at the end instead of jumping over the gap.
    test.move(-150);
    REQUIRE(*test.knob->value == 1);
    test.release(-150);
    REQUIRE(*test.knob->value == 1);
    REQUIRE(test.moves == 4);
}

TEST_CASE("dial wraps from one end to the other")
{
    fixture test;
    std::vector<dial::wrap_direction_t> wraps;
    test.knob->wrapped +=
        [&](dial::wrap_direction_t direction) { wraps.push_back(direction); };
    test.knob->wrap = true;
    test.knob->value = 0.9f;
    test.press(130);
    test.move(-130);
    REQUIRE(0.036 == test.value());
    test.move(130);
    test.release(130);
    REQUIRE(wraps == std::vector{dial::clockwise, dial::counter_clockwise});
}

TEST_CASE("dial steps with keys and the wheel")
{
    fixture test;
    test.knob->value = 0.5f;
    test.knob->force_active_focus();
    test.key(key_code::right);
    REQUIRE(0.6 == test.value());
    test.knob->step_size = 0.25f;
    test.key(key_code::up);
    REQUIRE(0.85 == test.value());
    test.key(key_code::left);
    REQUIRE(0.6 == test.value());
    test.key(key_code::home);
    REQUIRE(*test.knob->value == 0);
    test.key(key_code::end);
    REQUIRE(*test.knob->value == 1);
    REQUIRE(test.moves == 5);

    test.knob->value = 0.5f;
    wheel_event wheel;
    wheel.position = {50, 50};
    wheel.angle_delta = {0, 1};
    test.view.send_wheel_event(wheel);
    REQUIRE(*test.knob->value == 0.5f);
    test.knob->wheel_enabled = true;
    test.view.send_wheel_event(wheel);
    REQUIRE(0.75 == test.value());
}

TEST_CASE("dial snaps to steps")
{
    fixture test;
    test.knob->step_size = 0.25f;
    test.knob->snap_mode = dial::snap_always;
    test.knob->value = 0.25f;
    test.press(-20);
    REQUIRE(*test.knob->value == 0.5f);
    test.release(-20);
    test.knob->snap_mode = dial::snap_on_release;
    test.press(-20);
    REQUIRE(0.429 == test.value());
    test.release(-20);
    REQUIRE(*test.knob->value == 0.5f);
}

TEST_CASE("dial follows the distance in a linear input mode")
{
    fixture test;
    test.knob->value = 0.5f;
    test.knob->input_mode = dial::vertical;
    test.send(pointer_event_type::press, {50, 50});
    REQUIRE(*test.knob->value == 0.5f);
    test.send(pointer_event_type::move, {50, 30});
    REQUIRE(0.554 == test.value());
    test.send(pointer_event_type::move, {50, 0});
    REQUIRE(0.636 == test.value());
    test.send(pointer_event_type::release, {50, 0});
}

TEST_CASE("dial updates its value only on release when not live")
{
    fixture test;
    test.knob->live = false;
    test.press(-90);
    test.move(0);
    REQUIRE(*test.knob->value == 0);
    REQUIRE(*test.knob->position == Approx(0.5));
    test.release(0);
    REQUIRE(0.5 == test.value());
    test.press(90);
    REQUIRE(*test.knob->position == Approx(0.821).margin(0.001));
    test.view.cancel_pointer_sequence();
    REQUIRE(*test.knob->position == Approx(0.5));
}
