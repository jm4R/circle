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
void pointer(scene& view, pointer_event_type type, float x, float y,
             mouse_buttons held)
{
    pointer_event event;
    event.type = type;
    event.position = {x, y};
    event.buttons = held;
    event.button = type == pointer_event_type::move ? mouse_button::none
                                                    : mouse_button::left;
    view.send_pointer_event(event);
}
auto area(item& parent, float x = 0)
{
    auto value = parent.add<mouse_area>();
    value->x = x;
    value->width = value->height = 100;
    value->hover_enabled = true;
    auto face = value->add<rectangle>();
    face->anchors.fill(value);
    face->color =
        BIND((value->pressed, p), circle::color(p ? 0xb46b2e : 0x293e59));
    return value;
}
void begin(scene& view)
{
    pointer(view, pointer_event_type::move, 20, 20, mouse_buttons::none);
    pointer(view, pointer_event_type::press, 20, 20, mouse_buttons::left);
    pointer(view, pointer_event_type::move, 70, 20, mouse_buttons::left);
}
} // namespace
TEST_CASE("An item grab suppresses sibling hover until release",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto below = area(*view.content_item()),
         above = area(*view.content_item(), 50);
    below->hover_enabled = GENERATE(true, false);
    int releases = 0, clicks = 0;
    below->released += [&] { ++releases; };
    below->clicked += [&] { ++clicks; };
    begin(view);
    view.snapshot();
    REQUIRE(below->pressed);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    pointer(view, pointer_event_type::release, 70, 20, mouse_buttons::none);
    view.snapshot();
    REQUIRE_FALSE(below->pressed);
    REQUIRE_FALSE(below->contains_mouse);
    REQUIRE(above->contains_mouse);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 1);
}
TEST_CASE("MouseArea enabled changes preserve an already accepted sequence",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto below = area(*view.content_item()),
         above = area(*view.content_item(), 50);
    int clicks = 0, releases = 0, cancels = 0;
    below->clicked += [&] { ++clicks; };
    below->released += [&] { ++releases; };
    below->canceled += [&] { ++cancels; };
    begin(view);
    below->enabled = false;
    view.snapshot();
    REQUIRE(below->pressed);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    REQUIRE(cancels == 0);
    pointer(view, pointer_event_type::move, 71, 20, mouse_buttons::left);
    REQUIRE(below->contains_mouse);
    pointer(view, pointer_event_type::release, 71, 20, mouse_buttons::none);
    view.snapshot();
    REQUIRE_FALSE(below->pressed);
    REQUIRE_FALSE(below->contains_mouse);
    REQUIRE(above->contains_mouse);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 1);
    REQUIRE(cancels == 0);
    pointer(view, pointer_event_type::press, 20, 20, mouse_buttons::left);
    REQUIRE_FALSE(below->pressed);
    pointer(view, pointer_event_type::release, 20, 20, mouse_buttons::none);
    REQUIRE(clicks == 1);
}
TEST_CASE("Unavailable Item ancestors cancel a grabbed sequence",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto parent = view.content_item()->add<item>();
    parent->width = parent->height = 100;
    auto below = area(*parent), above = area(*view.content_item(), 50);
    int clicks = 0, releases = 0, cancels = 0;
    below->clicked += [&] { ++clicks; };
    below->released += [&] { ++releases; };
    below->canceled += [&] { ++cancels; };
    begin(view);
    SECTION("Disabled")
    {
        parent->enabled = false;
    }
    SECTION("Hidden")
    {
        parent->visible = false;
    }
    REQUIRE_FALSE(below->pressed);
    REQUIRE_FALSE(below->contains_mouse);
    REQUIRE(cancels == 1);
    view.snapshot();
    REQUIRE(above->contains_mouse);
    pointer(view, pointer_event_type::release, 70, 20, mouse_buttons::none);
    REQUIRE(releases == 0);
    REQUIRE(clicks == 0);
    REQUIRE(cancels == 1);
    parent->enabled = true;
    parent->visible = true;
    pointer(view, pointer_event_type::press, 20, 20, mouse_buttons::left);
    pointer(view, pointer_event_type::release, 20, 20, mouse_buttons::none);
    REQUIRE(clicks == 1);
}
TEST_CASE("Disabling hover during a grab preserves the current press",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto below = area(*view.content_item()),
         above = area(*view.content_item(), 50);
    begin(view);
    below->hover_enabled = false;
    view.snapshot();
    REQUIRE(below->pressed);
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    pointer(view, pointer_event_type::release, 70, 20, mouse_buttons::none);
    view.snapshot();
    REQUIRE_FALSE(below->contains_mouse);
    REQUIRE(above->contains_mouse);
}
TEST_CASE("Controls retain exclusive hover while their mouse is grabbed",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto below = view.content_item()->add<button>(),
         above = view.content_item()->add<button>();
    below->width = below->height = 100;
    above->x = 50;
    above->width = above->height = 100;
    begin(view);
    view.snapshot();
    REQUIRE(below->pressed);
    REQUIRE(below->hovered);
    REQUIRE_FALSE(above->hovered);
    pointer(view, pointer_event_type::release, 70, 20, mouse_buttons::none);
    view.snapshot();
    REQUIRE_FALSE(below->pressed);
    REQUIRE_FALSE(below->hovered);
    REQUIRE(above->hovered);
}

TEST_CASE("An unavailable grab may cancel the scene from its canceled handler",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto parent = view.content_item()->add<item>();
    parent->width = parent->height = 100;
    auto below = area(*parent);
    int cancels = 0;
    below->canceled += [&] {
        ++cancels;
        view.cancel_pointer_sequence();
    };
    begin(view);
    parent->enabled = false;
    REQUIRE_FALSE(below->pressed);
    REQUIRE(cancels == 1);
    pointer(view, pointer_event_type::release, 70, 20, mouse_buttons::none);
    REQUIRE(cancels == 1);
}

TEST_CASE("A render without visual changes preserves bare MouseArea hover "
          "after release",
          "[input][grab-hover]")
{
    runtime host;
    scene view{200, 100};
    auto below = view.content_item()->add<mouse_area>(),
         above = view.content_item()->add<mouse_area>();
    below->width = below->height = 100;
    below->hover_enabled = true;
    above->x = 50;
    above->width = above->height = 100;
    above->hover_enabled = true;
    begin(view);
    pointer(view, pointer_event_type::release, 70, 20, mouse_buttons::none);
    view.snapshot();
    REQUIRE(below->contains_mouse);
    REQUIRE_FALSE(above->contains_mouse);
    pointer(view, pointer_event_type::move, 71, 20, mouse_buttons::none);
    REQUIRE_FALSE(below->contains_mouse);
    REQUIRE(above->contains_mouse);
}
