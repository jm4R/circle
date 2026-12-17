#include <catch2/catch.hpp>
#include <circle/drag_handler.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/tap_handler.hpp>
using namespace circle;
namespace {
void send(scene& view, pointer_device_type device, pointer_event_type type,
          float x, float y)
{
    pointer_event e;
    e.device = device;
    e.type = type;
    e.position = {x, y};
    e.button = mouse_button::left;
    e.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                    : mouse_buttons::left;
    view.send_pointer_event(e);
}
} // namespace
TEST_CASE("Handler mouse-button filters do not reject touchscreen points",
          "[input][handler-filters]")
{
    const auto device =
        GENERATE(pointer_device_type::mouse, pointer_device_type::touch);
    const auto buttons = GENERATE(mouse_buttons::left, mouse_buttons::none,
                                  mouse_buttons::right);
    const bool use_drag = GENERATE(false, true);
    const bool accepted = device == pointer_device_type::touch ||
                          buttons == mouse_buttons::none ||
                          buttons == mouse_buttons::left;
    runtime host;
    int taps = 0;
    scene view{400, 300};
    auto tile = view.content_item()->add<rectangle>();
    tile->width = 300;
    tile->height = 200;
    if (use_drag)
    {
        auto drag = tile->add<drag_handler>();
        drag->accepted_buttons = buttons;
        drag->drag_threshold = 10;
        drag->target = item_ptr{};
        send(view, device, pointer_event_type::press, 100, 100);
        send(view, device, pointer_event_type::move, 124, 100);
        CHECK(*drag->active == accepted);
        send(view, device, pointer_event_type::move, 140, 100);
        CHECK(drag->persistent_translation->x == (accepted ? 40 : 0));
        send(view, device, pointer_event_type::release, 140, 100);
        CHECK_FALSE(drag->active);
    }
    else
    {
        auto tap = tile->add<tap_handler>();
        tap->accepted_buttons = buttons;
        tap->tapped += [&] { ++taps; };
        send(view, device, pointer_event_type::press, 100, 100);
        CHECK(*tap->pressed == accepted);
        send(view, device, pointer_event_type::release, 100, 100);
        CHECK_FALSE(tap->pressed);
        CHECK(taps == (accepted ? 1 : 0));
    }
}
TEST_CASE("Tap threshold compares each scene component independently",
          "[input][handler-filters]")
{
    const int index = GENERATE(0, 1, 2, 3);
    const auto device =
        GENERATE(pointer_device_type::mouse, pointer_device_type::touch);
    const point moves[] = {{8, 8}, {10, 0}, {11, 0}, {0, 11}};
    const bool valid = index < 2;
    runtime host;
    int taps = 0, cancels = 0;
    scene view{400, 300};
    auto tile = view.content_item()->add<rectangle>();
    tile->width = 300;
    tile->height = 200;
    auto tap = tile->add<tap_handler>();
    tap->drag_threshold = 10;
    tap->tapped += [&] { ++taps; };
    tap->canceled += [&] { ++cancels; };
    send(view, device, pointer_event_type::press, 100, 100);
    send(view, device, pointer_event_type::move, 100 + moves[index].x,
         100 + moves[index].y);
    CHECK(*tap->pressed == valid);
    CHECK(cancels == (valid ? 0 : 1));
    send(view, device, pointer_event_type::release, 100 + moves[index].x,
         100 + moves[index].y);
    CHECK_FALSE(tap->pressed);
    CHECK(taps == (valid ? 1 : 0));
}

TEST_CASE("Tap bounds apply on release and during drag-threshold motion",
          "[input][handler-filters]")
{
    runtime host;
    scene view{300, 200};
    auto tile = view.content_item()->add<rectangle>();
    tile->x = 20;
    tile->width = 100;
    tile->height = 70;
    auto tap = tile->add<tap_handler>();
    using policy = tap_handler::gesture_policy_t;
    tap->gesture_policy =
        GENERATE(policy::drag_threshold, policy::within_bounds,
                 policy::release_within_bounds, policy::drag_within_bounds);
    int taps = 0;
    int cancels = 0;
    handler_point canceled_point;
    tap->tapped += [&] { ++taps; };
    tap->canceled += [&](const handler_point& point) {
        ++cancels;
        canceled_point = point;
    };

    const auto pointer = [&](pointer_event_type type, float x) {
        send(view, pointer_device_type::mouse, type, x, 30);
    };

    SECTION("A release beyond the parent cancels without an intervening move")
    {
        pointer(pointer_event_type::press, 118);
        REQUIRE(tap->pressed);
        pointer(pointer_event_type::release, 122);
        REQUIRE_FALSE(tap->pressed);
        REQUIRE(cancels == 1);
        REQUIRE(canceled_point.position.x == Approx(102));
        REQUIRE(taps == 0);
    }

    SECTION("Only ReleaseWithinBounds can leave and reenter")
    {
        const bool survives =
            tap->gesture_policy == policy::release_within_bounds;
        pointer(pointer_event_type::press, 118);
        pointer(pointer_event_type::move, 122);
        REQUIRE(*tap->pressed == survives);
        REQUIRE(cancels == (survives ? 0 : 1));
        pointer(pointer_event_type::move, 118);
        pointer(pointer_event_type::release, 118);
        REQUIRE_FALSE(tap->pressed);
        REQUIRE(taps == (survives ? 1 : 0));
    }

    SECTION("A point within the margin remains eligible")
    {
        tap->margin = 6;
        pointer(pointer_event_type::press, 121);
        REQUIRE(tap->pressed);
        pointer(pointer_event_type::move, 123);
        REQUIRE(tap->pressed);
        pointer(pointer_event_type::release, 124);
        REQUIRE_FALSE(tap->pressed);
        REQUIRE(cancels == 0);
        REQUIRE(taps == 1);
    }
}
