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
        tile = view.content_item()->add<rectangle>();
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

TEST_CASE(
    "Disabling a grabbed drag handler waits for release without cancellation",
    "[input][drag-lifecycle]")
{
    runtime host;
    int cancels = 0;
    scene view{1000, 800};
    drag_target target{view};
    target.handler->canceled += [&] { ++cancels; };
    send(view, pointer_event_type::press, 130, 95);
    send(view, pointer_event_type::move, 180, 135);
    target.handler->enabled = false;
    send(view, pointer_event_type::move, 190, 145);
    CHECK(target.handler->active);
    CHECK(*target.tile->x == 130);
    CHECK(*target.tile->y == 100);
    CHECK(cancels == 0);
    send(view, pointer_event_type::release, 190, 145);
    CHECK_FALSE(target.handler->active);
    CHECK(*target.handler->active_translation == point{});
    CHECK(cancels == 0);
}

TEST_CASE(
    "Releasing a touch advances the other grabbed touch's stationary sample",
    "[input][drag-lifecycle]")
{
    runtime host;
    scene view{1000, 800};
    drag_target left{view}, right{view};
    right.tile->x = 480;
    right.bounds();
    const auto touch = [&](pointer_event_type type, int id, float x, float y) {
        pointer_event e;
        e.device = pointer_device_type::touch;
        e.id = id;
        e.type = type;
        e.position = {x, y};
        e.button = mouse_button::left;
        e.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                        : mouse_buttons::left;
        view.send_pointer_event(e);
    };
    touch(pointer_event_type::press, 1, 130, 95);
    touch(pointer_event_type::press, 2, 530, 95);
    touch(pointer_event_type::move, 1, 180, 135);
    touch(pointer_event_type::move, 1, 230, 165);
    touch(pointer_event_type::move, 2, 490, 185);
    REQUIRE(right.handler->active);
    REQUIRE(*right.handler->active_translation == point{});
    touch(pointer_event_type::release, 1, 230, 165);
    CHECK(right.handler->active);
    CHECK(*right.handler->active_translation == point{-40, 90});
    CHECK(*right.handler->persistent_translation == point{20, 90});
    touch(pointer_event_type::move, 2, 580, 135);
    CHECK(*right.handler->persistent_translation == point{110, 50});
    touch(pointer_event_type::release, 2, 580, 135);
    CHECK_FALSE(right.handler->active);
}

TEST_CASE("Canceling a drag releases both its passive and exclusive grabs",
          "[input][drag-lifecycle]")
{
    runtime host;
    int cancels = 0;
    std::vector<grab_transition> transitions;
    scene view{1000, 800};
    drag_target target{view};
    target.handler->canceled += [&] { ++cancels; };
    target.handler->grab_changed +=
        [&](grab_transition type, const handler_point&) {
            transitions.push_back(type);
        };
    send(view, pointer_event_type::press, 130, 95);
    send(view, pointer_event_type::move, 180, 135);
    pointer_event cancel;
    cancel.type = pointer_event_type::cancel;
    view.send_pointer_event(cancel);
    CHECK_FALSE(target.handler->active);
    CHECK(*target.handler->active_translation == point{});
    CHECK(cancels == 2);
    const std::vector<grab_transition> expected{
        grab_transition::grab_passive,
        grab_transition::grab_exclusive,
        grab_transition::cancel_grab_exclusive,
        grab_transition::cancel_grab_exclusive,
        grab_transition::ungrab_exclusive,
        grab_transition::ungrab_passive};
    CHECK(transitions == expected);
}

TEST_CASE("Grab notifications can reset the scene without keeping a stale grab",
          "[input][handler-grab-lifetime]")
{
    const bool during_passive = GENERATE(true, false);
    bool interrupted = false;
    runtime host;
    scene view{1000, 800};
    drag_target target{view};
    target.handler->grab_changed += [&](grab_transition type,
                                        const handler_point&) {
        const auto selected = during_passive ? grab_transition::grab_passive
                                             : grab_transition::grab_exclusive;
        if (!interrupted && type == selected)
        {
            interrupted = true;
            view.cancel_pointer_sequence();
        }
    };
    send(view, pointer_event_type::press, 130, 95);
    if (!during_passive)
    {
        send(view, pointer_event_type::move, 180, 135);
    }
    REQUIRE(interrupted);
    REQUIRE_FALSE(target.handler->active);
    send(view, pointer_event_type::press, *target.tile->x + 50,
         *target.tile->y + 35);
    send(view, pointer_event_type::move, *target.tile->x + 80,
         *target.tile->y + 35);
    REQUIRE(target.handler->active);
}
