#include <catch2/catch.hpp>
#include <circle/controls/button.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <private/gfx.hpp>
using namespace circle;
namespace {
void move_pointer(scene& view, float x, float y)
{
    pointer_event event;
    event.type = pointer_event_type::move;
    event.position = {x, y};
    view.send_pointer_event(event);
}
void click_pointer(scene& view, float x, float y)
{
    pointer_event event;
    event.type = pointer_event_type::press;
    event.position = {x, y};
    event.button = mouse_button::left;
    event.buttons = mouse_buttons::left;
    view.send_pointer_event(event);
    event.type = pointer_event_type::release;
    event.buttons = mouse_buttons::none;
    view.send_pointer_event(event);
}
auto make_area(item& parent, float x = 0, float y = 0)
{
    auto area = parent.add<mouse_area>();
    area->x = x;
    area->y = y;
    area->width = area->height = 100;
    area->hover_enabled = true;
    return area;
}
} // namespace
TEST_CASE("Hover follows sibling stacking instead of geometric overlap",
          "[input][hover-routing]")
{
    int exits = 0;
    runtime host;
    scene view{200, 100};
    auto below = make_area(*view.content_item()),
         above = make_area(*view.content_item(), 50);
    below->exited += [&] { ++exits; };
    move_pointer(view, 20, 20);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    move_pointer(view, 70, 20);
    REQUIRE_FALSE(below->contains_mouse);
    REQUIRE(above->contains_mouse);
    REQUIRE(exits == 1);
    move_pointer(view, 20, 20);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
}
TEST_CASE("Hover reaches each containing ancestor of the hovered child",
          "[input][hover-routing]")
{
    runtime host;
    scene view{200, 100};
    auto parent = make_area(*view.content_item()),
         child = make_area(*parent, 20, 20);
    child->width = child->height = 40;
    int entries = 0, exits = 0;
    parent->entered += [&] { ++entries; };
    parent->exited += [&] { ++exits; };
    move_pointer(view, 30, 30);
    REQUIRE(parent->contains_mouse);
    REQUIRE(child->contains_mouse);
    REQUIRE(entries == 1);
    move_pointer(view, 10, 10);
    REQUIRE(parent->contains_mouse);
    REQUIRE_FALSE(child->contains_mouse);
    REQUIRE(exits == 0);
    move_pointer(view, 30, 30);
    REQUIRE(entries == 1);
    move_pointer(view, 150, 80);
    REQUIRE(exits == 1);
    REQUIRE_FALSE(child->contains_mouse);
}
TEST_CASE("MouseArea without hover allows the area below to hover",
          "[input][hover-routing]")
{
    runtime host;
    scene view{100, 100};
    auto below = make_area(*view.content_item()),
         above = make_area(*view.content_item());
    above->hover_enabled = false;
    int clicks = 0;
    above->clicked += [&] { ++clicks; };
    move_pointer(view, 20, 20);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    click_pointer(view, 20, 20);
    REQUIRE(clicks == 1);
}
TEST_CASE("Disabled MouseArea passes hover and presses below",
          "[input][hover-routing]")
{
    runtime host;
    scene view{100, 100};
    auto below = make_area(*view.content_item()),
         above = make_area(*view.content_item());
    above->enabled = false;
    int below_clicks = 0, above_clicks = 0;
    below->clicked += [&] { ++below_clicks; };
    above->clicked += [&] { ++above_clicks; };
    move_pointer(view, 20, 20);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    click_pointer(view, 20, 20);
    REQUIRE(below_clicks == 1);
    REQUIRE(above_clicks == 0);
}
TEST_CASE("A frame refreshes hover after a stationary scene mutation",
          "[input][hover-routing]")
{
    runtime host;
    scene view{100, 100};
    auto below = make_area(*view.content_item()),
         above = make_area(*view.content_item());
    move_pointer(view, 20, 20);
    REQUIRE(above->contains_mouse);
    SECTION("Visibility")
    {
        above->visible = false;
    }
    SECTION("Enabled")
    {
        above->enabled = false;
    }
    SECTION("Hover enabled")
    {
        above->hover_enabled = false;
    }
    SECTION("Geometry")
    {
        above->x = 150;
    }
    SECTION("Stacking")
    {
        above->z = -1;
    }
    view.snapshot();
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
}
TEST_CASE("Changing clip refreshes hover over overflow",
          "[input][hover-routing]")
{
    runtime host;
    scene view{200, 100};
    auto container = view.content_item()->add<item>();
    container->width = container->height = 50;
    auto child = make_area(*container, 30, 0);
    move_pointer(view, 70, 20);
    REQUIRE(child->contains_mouse);
    container->clip = true;
    view.snapshot();
    REQUIRE_FALSE(child->contains_mouse);
    container->clip = false;
    view.snapshot();
    REQUIRE(child->contains_mouse);
}
TEST_CASE("Occluding sibling clears a control hover state",
          "[input][hover-routing]")
{
    runtime host;
    scene view{200, 100};
    auto below = view.content_item()->add<button>(),
         above = view.content_item()->add<button>();
    below->width = below->height = 100;
    above->x = 50;
    above->width = above->height = 100;
    move_pointer(view, 20, 20);
    REQUIRE(below->hovered);
    move_pointer(view, 70, 20);
    REQUIRE_FALSE(below->hovered);
    REQUIRE(above->hovered);
}

TEST_CASE("A stationary hover refresh does not synthesize motion payloads",
          "[input][hover-routing]")
{
    runtime host;
    scene view{200, 100};
    auto parent = make_area(*view.content_item()),
         child = make_area(*parent, 20, 20);
    child->width = child->height = 40;
    int parent_moves = 0, child_moves = 0;
    parent->position_changed += [&] { ++parent_moves; };
    child->position_changed += [&] { ++child_moves; };
    move_pointer(view, 30, 30);
    REQUIRE(parent_moves == 1);
    REQUIRE(child_moves == 1);
    view.snapshot();
    view.snapshot();
    REQUIRE(parent_moves == 1);
    REQUIRE(child_moves == 1);
}
