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
    auto tile = view.content_item->add<rectangle>();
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
    auto tile = view.content_item->add<rectangle>();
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
