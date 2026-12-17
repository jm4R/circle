#include <catch2/catch.hpp>
#include <circle/drag_handler.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
void pointer(scene& view, pointer_event_type type, float x, float y)
{
    pointer_event event;
    event.type = type;
    event.position = {x, y};
    event.button = mouse_button::left;
    event.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                        : mouse_buttons::left;
    view.send_pointer_event(event);
}
auto tile(item& parent)
{
    auto value = parent.add<rectangle>();
    value->x = 90;
    value->y = 110;
    value->width = 100;
    value->height = 70;
    return value;
}
void move_twice(scene& view, item& target)
{
    const auto center = target.map_to_scene(50, 35);
    pointer(view, pointer_event_type::press, center.first, center.second);
    pointer(view, pointer_event_type::move, center.first + 30,
            center.second + 20);
    pointer(view, pointer_event_type::move, center.first + 60,
            center.second + 40);
}
} // namespace
TEST_CASE("Drag centroid follows a transformed target after movement",
          "[input][drag-spaces]")
{
    runtime host;
    scene view{1000, 800};
    auto target = tile(*view.content_item());
    const bool rotate = GENERATE(false, true);
    target->scale = rotate ? .8f : 1.5f;
    target->rotation = rotate ? 30.f : 0.f;
    auto drag = target->add<drag_handler>();
    drag->snap_mode = drag_handler::snap_mode_t::no_snap;
    move_twice(view, *target);
    REQUIRE(drag->active);
    CHECK(*target->x == Approx(150));
    CHECK(*target->y == Approx(150));
    CHECK(drag->centroid->position.x == Approx(50).margin(.001));
    CHECK(drag->centroid->position.y == Approx(35).margin(.001));
    CHECK(drag->centroid->press_position.x == Approx(50).margin(.001));
    CHECK(drag->centroid->press_position.y == Approx(35).margin(.001));
    CHECK(*drag->active_translation == point{60, 40});
}
TEST_CASE("Drag translations use scene units with a transformed ancestor",
          "[input][drag-spaces]")
{
    runtime host;
    scene view{1000, 800};
    auto parent = view.content_item()->add<item>();
    parent->x = 24;
    parent->y = 180;
    parent->width = 290;
    parent->height = 360;
    parent->scale = 1.25f;
    parent->rotation = 20;
    auto target = tile(*parent);
    target->scale = 1.5f;
    auto drag = target->add<drag_handler>();
    drag->snap_mode = drag_handler::snap_mode_t::no_snap;
    move_twice(view, *target);
    CHECK(drag->active_translation->x == Approx(60));
    CHECK(drag->active_translation->y == Approx(40));
    CHECK(drag->persistent_translation->x == Approx(60));
    CHECK(drag->persistent_translation->y == Approx(40));
    CHECK(drag->centroid->position.x == Approx(50).margin(.001));
    CHECK(drag->centroid->position.y == Approx(35).margin(.001));
    CHECK(drag->centroid->press_position.x == Approx(50).margin(.001));
    CHECK(drag->centroid->press_position.y == Approx(35).margin(.001));
}
TEST_CASE(
    "A null-target drag reports scene translation without moving its scope",
    "[input][drag-spaces]")
{
    runtime host;
    scene view{1000, 800};
    auto target = tile(*view.content_item());
    target->scale = 1.3f;
    target->rotation = -25;
    auto drag = target->add<drag_handler>();
    drag->target = item_ptr{};
    move_twice(view, *target);
    CHECK(drag->centroid->press_position.x == Approx(50).margin(.001));
    CHECK(drag->centroid->press_position.y == Approx(35).margin(.001));
    CHECK(*target->x == 90);
    CHECK(*target->y == 110);
    CHECK(*drag->active_translation == point{60, 40});
    CHECK(*drag->persistent_translation == point{60, 40});
}
