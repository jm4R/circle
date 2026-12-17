#include <catch2/catch.hpp>
#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
namespace {
void send(scene& view, pointer_event_type type, float x = 50)
{
    pointer_event event;
    event.type = type;
    event.position = {x, 50};
    event.button = type == pointer_event_type::move ? mouse_button::none
                                                    : mouse_button::left;
    event.buttons = type == pointer_event_type::press ? mouse_buttons::left
                                                      : mouse_buttons::none;
    view.send_pointer_event(event);
}
struct targets
{
    tracking_ptr<mouse_area> parent, child;
    explicit targets(scene& view)
    {
        parent = view.content_item()->add<mouse_area>();
        parent->x = 30;
        parent->width = parent->height = 100;
        parent->hover_enabled = true;
        child = parent->add<mouse_area>();
        child->x = -30;
        child->width = child->height = 100;
        child->hover_enabled = true;
        child->z = -1;
    }
};
} // namespace
TEST_CASE("Pointer targeting places a parent ahead of its negative-z child",
          "[input][negative-z]")
{
    runtime host;
    scene view{200, 120};
    targets pair{view};
    REQUIRE(view.content_item()->find_mouse_target(50, 50) ==
            pair.parent.get());
    REQUIRE(view.content_item()->find_mouse_target(10, 50) == pair.child.get());
    pair.child->z = 0;
    REQUIRE(view.content_item()->find_mouse_target(50, 50) == pair.child.get());
    pair.child->z = -1;
    pair.parent->clip = true;
    REQUIRE(view.content_item()->find_mouse_target(10, 50) == nullptr);
}
TEST_CASE("A rejected parent press reaches its negative-z child",
          "[input][negative-z]")
{
    runtime host;
    int parent_presses = 0, child_presses = 0, parent_clicks = 0,
        child_clicks = 0;
    scene view{200, 120};
    targets pair{view};
    const bool reject = GENERATE(false, true);
    pair.parent->pressed_changed += [&](mouse_event& e) {
        ++parent_presses;
        e.accepted = !reject;
    };
    pair.child->pressed_changed += [&] { ++child_presses; };
    pair.parent->clicked += [&] { ++parent_clicks; };
    pair.child->clicked += [&] { ++child_clicks; };
    send(view, pointer_event_type::press);
    REQUIRE(parent_presses == 1);
    REQUIRE(child_presses == (reject ? 1 : 0));
    REQUIRE(*pair.parent->pressed == !reject);
    REQUIRE(*pair.child->pressed == reject);
    send(view, pointer_event_type::release);
    REQUIRE(parent_clicks == (reject ? 0 : 1));
    REQUIRE(child_clicks == (reject ? 1 : 0));
}

TEST_CASE("A parent grab preserves its descendants' previous hover state",
          "[input][negative-z-hover]")
{
    runtime host;
    scene view{220, 120};
    targets pair{view};
    send(view, pointer_event_type::move);
    REQUIRE(pair.parent->contains_mouse);
    REQUIRE(pair.child->contains_mouse);
    send(view, pointer_event_type::press);
    REQUIRE(pair.parent->pressed);
    send(view, pointer_event_type::move, 120);
    REQUIRE(pair.parent->contains_mouse);
    REQUIRE(pair.child->contains_mouse);
    send(view, pointer_event_type::move, 180);
    REQUIRE_FALSE(pair.parent->contains_mouse);
    REQUIRE(pair.child->contains_mouse);
    send(view, pointer_event_type::release, 180);
    send(view, pointer_event_type::move, 181);
    REQUIRE_FALSE(pair.child->contains_mouse);
}
