#include <catch2/catch.hpp>
#include <circle/controls/button.hpp>
#include <circle/loader.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/tap_handler.hpp>
using namespace circle;
namespace {
void send(scene& view, pointer_event_type type, float x, float y = 48)
{
    pointer_event e;
    e.type = type;
    e.position = {x, y};
    e.button = mouse_button::left;
    e.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                    : mouse_buttons::left;
    view.send_pointer_event(e);
}
void unload_from_tap(int mode)
{
    runtime host;
    int unloads = 0, clicks = 0;
    tracking_ptr<tap_handler> handler;
    scene view{500, 300};
    auto slot = view.content_item()->add<loader>();
    slot->width = 240;
    slot->height = 96;
    auto fire = [slot, &unloads](int cause, int expected) mutable {
        if (cause == expected && unloads == 0)
        {
            ++unloads;
            slot->active = false;
        }
    };
    slot->set_component<rectangle>([&, fire](rectangle& tile) mutable {
        auto tap = tile.add<tap_handler>();
        handler = tap;
        tap->drag_threshold = 10;
        tap->long_press_threshold = mode == 3 ? 0.2f : 3.f;
        tap->pressed.value_changed() += [fire, mode](bool value) mutable {
            if (value)
            {
                fire(0, mode);
            }
            else
            {
                fire(4, mode);
            }
        };
        tap->point.value_changed() +=
            [fire, mode](const handler_point& value) mutable {
                if (value.scene_position.x != 0)
                {
                    fire(1, mode);
                }
                else
                {
                    fire(10, mode);
                }
            };
        tap->tapped += [fire, mode]() mutable { fire(2, mode); };
        tap->long_pressed += [fire, mode]() mutable { fire(3, mode); };
        tap->time_held.value_changed() += [fire, mode](unit value) mutable {
            if (value == 0)
            {
                fire(5, mode);
            }
            else if (value > 0)
            {
                fire(6, mode);
            }
        };
        tap->tap_count.value_changed() += [fire, mode](int value) mutable {
            if (value > 0)
            {
                fire(7, mode);
            }
        };
        tap->single_tapped += [fire, mode]() mutable { fire(8, mode); };
        tap->canceled += [fire, mode]() mutable { fire(9, mode); };
        tap->double_tapped += [fire, mode]() mutable { fire(11, mode); };
    });
    auto heartbeat = view.content_item()->add<button>();
    heartbeat->x = 300;
    heartbeat->y = 150;
    heartbeat->width = 150;
    heartbeat->height = 60;
    heartbeat->clicked += [&] { ++clicks; };
    send(view, pointer_event_type::press, 120);
    if (mode == 3)
    {
        host.advance(std::chrono::milliseconds{250});
    }
    if (mode == 9)
    {
        send(view, pointer_event_type::move, 160);
    }
    send(view, pointer_event_type::release, mode == 9 ? 160 : 120);
    if (mode == 11)
    {
        send(view, pointer_event_type::press, 120);
        send(view, pointer_event_type::release, 120);
    }
    CHECK_FALSE(*slot->item);
    CHECK_FALSE(handler);
    CHECK(unloads == 1);
    send(view, pointer_event_type::press, 375, 180);
    send(view, pointer_event_type::release, 375, 180);
    CHECK(clicks == 1);
}
} // namespace
TEST_CASE("A tap may unload its Loader from pressed",
          "[input][tap-callback-lifetime]")
{
    unload_from_tap(0);
}
TEST_CASE("A tap may unload its Loader from point",
          "[input][tap-callback-lifetime]")
{
    unload_from_tap(1);
}
TEST_CASE("A tap may unload its Loader from tapped",
          "[input][tap-callback-lifetime]")
{
    unload_from_tap(2);
}
TEST_CASE("A tap may unload its Loader from longPressed",
          "[input][tap-callback-lifetime]")
{
    unload_from_tap(3);
}

TEST_CASE("Tap cleanup notifications may destroy their owning handler",
          "[input][tap-callback-lifetime]")
{
    unload_from_tap(GENERATE(4, 5, 6, 7, 8, 9, 10, 11));
}
