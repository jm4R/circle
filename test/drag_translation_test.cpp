#include <catch2/catch.hpp>
#include <circle/drag_handler.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
void send(scene& view, pointer_event_type type, float x, float y)
{
    pointer_event event;
    event.type = type;
    event.position = {x, y};
    event.button = mouse_button::left;
    event.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                        : mouse_buttons::left;
    view.send_pointer_event(event);
}
struct drag_target
{
    tracking_ptr<rectangle> tile;
    tracking_ptr<drag_handler> handler;
    explicit drag_target(scene& view)
    {
        tile = view.content_item->add<rectangle>();
        tile->x = 80;
        tile->y = 60;
        tile->width = 100;
        tile->height = 70;
        handler = tile->add<drag_handler>();
        handler->drag_threshold = 10;
    }
    void bounds()
    {
        handler->x_axis.minimum = 20;
        handler->x_axis.maximum = 240;
        handler->y_axis.minimum = 50;
        handler->y_axis.maximum = 230;
    }
};
} // namespace
TEST_CASE("Drag activation moves the target before publishing translation",
          "[input][drag-translation]")
{
    runtime host;
    unit delta_sum = 0;
    scene view{1000, 800};
    drag_target target{view};
    target.handler->x_axis.active_value_changed +=
        [&](unit delta) { delta_sum += delta; };
    send(view, pointer_event_type::press, 130, 95);
    send(view, pointer_event_type::move, 180, 135);
    CHECK(*target.tile->x == 130);
    CHECK(*target.tile->y == 100);
    CHECK(target.handler->active);
    CHECK(*target.handler->active_translation == point{});
    CHECK(*target.handler->persistent_translation == point{});
    send(view, pointer_event_type::move, 190, 145);
    CHECK(*target.handler->active_translation == point{60, 50});
    CHECK(*target.handler->persistent_translation == point{60, 50});
    send(view, pointer_event_type::release, 220, 165);
    CHECK(*target.tile->x == 170);
    CHECK(*target.tile->y == 130);
    CHECK_FALSE(target.handler->active);
    CHECK(*target.handler->active_translation == point{});
    CHECK(*target.handler->persistent_translation == point{90, 70});
    CHECK(*target.handler->x_axis.active_value == 0);
    CHECK(delta_sum == 90);
}
TEST_CASE("Drag translation remains independent of constrained target geometry",
          "[input][drag-translation]")
{
    runtime host;
    scene view{1000, 800};
    drag_target target{view};
    target.bounds();
    send(view, pointer_event_type::press, 130, 95);
    send(view, pointer_event_type::move, 630, 595);
    send(view, pointer_event_type::move, 640, 605);
    CHECK(*target.tile->x == 240);
    CHECK(*target.tile->y == 230);
    CHECK(*target.handler->active_translation == point{510, 510});
    CHECK(*target.handler->persistent_translation == point{240, 230});
    send(view, pointer_event_type::release, 640, 605);
    CHECK(*target.handler->active_translation == point{});
    target.handler->persistent_translation = point{};
    CHECK(*target.handler->persistent_translation == point{20, 50});
    CHECK(*target.tile->x == 240);
    CHECK(*target.tile->y == 230);
}
TEST_CASE("Persistent drag translation accumulates constrained increments",
          "[input][drag-translation]")
{
    runtime host;
    scene view{1000, 800};
    drag_target target{view};
    target.bounds();
    send(view, pointer_event_type::press, 130, 95);
    send(view, pointer_event_type::move, 90, 55);
    send(view, pointer_event_type::move, 89, 54);
    CHECK(*target.handler->active_translation == point{-41, -41});
    CHECK(*target.handler->persistent_translation == point{20, 50});
    send(view, pointer_event_type::move, 130, 95);
    CHECK(*target.handler->active_translation == point{});
    CHECK(*target.handler->persistent_translation == point{61, 91});
    CHECK(*target.tile->x == 80);
    CHECK(*target.tile->y == 60);
}
