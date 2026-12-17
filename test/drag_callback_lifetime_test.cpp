#include <catch2/catch.hpp>
#include <circle/controls/button.hpp>
#include <circle/drag_handler.hpp>
#include <circle/loader.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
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
void unload_from_drag(int mode)
{
    runtime host;
    int unloads = 0, clicks = 0;
    tracking_ptr<drag_handler> handler;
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
        auto drag = tile.add<drag_handler>();
        handler = drag;
        drag->drag_threshold = 10;
        drag->y_axis.enabled = false;
        drag->centroid.value_changed() += [drag, fire, mode]() mutable {
            if (drag->centroid->scene_position.x != 0)
            {
                fire(0, mode);
            }
            if (drag && *drag->active &&
                drag->centroid->scene_position.x -
                        drag->centroid->scene_press_position.x >=
                    50)
            {
                fire(2, mode);
            }
        };
        drag->active.value_changed() += [drag, fire, mode]() mutable {
            if (*drag->active)
            {
                fire(1, mode);
            }
        };
        drag->x_axis.active_value_changed += [fire, mode](unit delta) mutable {
            if (delta != 0)
            {
                fire(3, mode);
            }
        };
    });
    auto heartbeat = view.content_item()->add<button>();
    heartbeat->x = 300;
    heartbeat->y = 150;
    heartbeat->width = 150;
    heartbeat->height = 60;
    heartbeat->clicked += [&] { ++clicks; };
    send(view, pointer_event_type::press, 120);
    send(view, pointer_event_type::move, 150);
    send(view, pointer_event_type::move, 180);
    send(view, pointer_event_type::release, 180);
    CHECK_FALSE(*slot->item);
    CHECK_FALSE(handler);
    CHECK(unloads == 1);
    send(view, pointer_event_type::press, 375, 180);
    send(view, pointer_event_type::release, 375, 180);
    CHECK(clicks == 1);
}
} // namespace
TEST_CASE("A drag may unload its Loader from the initial centroid",
          "[input][drag-callback-lifetime]")
{
    unload_from_drag(0);
}
TEST_CASE("A drag may unload its Loader from activeChanged",
          "[input][drag-callback-lifetime]")
{
    unload_from_drag(1);
}
TEST_CASE("A drag may unload its Loader from the moving centroid",
          "[input][drag-callback-lifetime]")
{
    unload_from_drag(2);
}
TEST_CASE("A drag may unload its Loader from an axis callback",
          "[input][drag-callback-lifetime]")
{
    unload_from_drag(3);
}
