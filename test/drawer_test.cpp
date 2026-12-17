#include <circle/controls/button.hpp>
#include <circle/controls/drawer.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

void send_pointer(scene& host, pointer_event_type type, point position,
                  int milliseconds = 0,
                  pointer_device_type device = pointer_device_type::mouse)
{
    pointer_event pointer{};
    pointer.type = type;
    pointer.device = device;
    pointer.position = position;
    pointer.timestamp = static_cast<std::uint64_t>(milliseconds) * 1000000;
    pointer.button = type == pointer_event_type::move ? mouse_button::none
                                                      : mouse_button::left;
    pointer.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                          : mouse_buttons::left;
    host.send_pointer_event(pointer);
}

} // namespace

TEST_CASE("Drawer follows its edge and publishes animated position", "[drawer]")
{
    runtime service;
    scene host{service, 400, 300};
    auto panel = host.content_item()->add<drawer>();
    panel->width = 100;
    panel->height = 80;

    REQUIRE(*panel->edge == drawer::left_edge);
    REQUIRE(*panel->drag_margin == 10);
    REQUIRE(panel->interactive);
    REQUIRE(panel->modal);
    REQUIRE(panel->dim);
    REQUIRE(*panel->close_policy ==
            (popup::close_on_escape | popup::close_on_release_outside));
    REQUIRE_FALSE(panel->visible);

    panel->open();
    REQUIRE(panel->visible);
    REQUIRE_FALSE(panel->opened);
    REQUIRE(*panel->x == -100);
    service.advance(std::chrono::milliseconds{90});
    REQUIRE(*panel->position == Approx(.5f));
    REQUIRE(*panel->x == Approx(-50));

    panel->close();
    REQUIRE(panel->visible);
    REQUIRE(*panel->position == Approx(.5f));
    service.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(panel->visible);
    REQUIRE(*panel->position == 0);

    panel->open();
    service.advance(std::chrono::milliseconds{200});
    REQUIRE(panel->opened);
    panel->edge = drawer::right_edge;
    panel->y = 20;
    REQUIRE(*panel->x == 300);
    REQUIRE(*panel->y == 20);
    host.width = 500;
    REQUIRE(*panel->x == 400);

    panel->position = -1;
    REQUIRE(*panel->position == 0);
    REQUIRE(*panel->x == 500);
    panel->position = 2;
    REQUIRE(*panel->position == 1);
    REQUIRE(*panel->x == 400);

    panel->edge = drawer::top_edge;
    REQUIRE(*panel->y == 0);
    panel->edge = drawer::bottom_edge;
    REQUIRE(*panel->y == 220);
    host.height = 400;
    REQUIRE(*panel->y == 320);
    panel->position = .25f;
    REQUIRE(*panel->y == 380);
}

TEST_CASE("Drawer handles edge swipes and interactive dismissal", "[drawer]")
{
    runtime service;
    scene host{service, 400, 300};
    auto panel = host.content_item()->add<drawer>();
    panel->edge = drawer::right_edge;
    panel->width = 100;
    panel->height = 260;
    panel->y = 40;

    const auto press = pointer_event_type::press;
    const auto motion = pointer_event_type::move;
    const auto release = pointer_event_type::release;
    constexpr auto touch = pointer_device_type::touch;

    SECTION("a touch swipe opens and a mouse swipe closes")
    {
        send_pointer(host, press, {398, 150}, 10, touch);
        send_pointer(host, motion, {340, 150}, 400, touch);
        REQUIRE(panel->visible);
        REQUIRE_FALSE(panel->opened);
        REQUIRE(*panel->position == Approx(.58f));
        send_pointer(host, release, {327, 150}, 500, touch);
        service.advance(std::chrono::milliseconds{200});
        REQUIRE(panel->opened);
        REQUIRE(*panel->position == 1);

        send_pointer(host, press, {310, 150}, 600);
        send_pointer(host, motion, {380, 150}, 1000);
        REQUIRE(*panel->position == Approx(.3f));
        send_pointer(host, release, {380, 150}, 1100);
        service.advance(std::chrono::milliseconds{200});
        REQUIRE_FALSE(panel->visible);
    }

    SECTION("canceling an opening swipe closes the drawer")
    {
        send_pointer(host, press, {398, 150}, 10);
        send_pointer(host, motion, {340, 150}, 400);
        REQUIRE(panel->visible);
        host.cancel_pointer_sequence();
        service.advance(std::chrono::milliseconds{200});
        REQUIRE_FALSE(panel->visible);
        REQUIRE(*panel->position == 0);
    }

    SECTION("the drag margin disables opening swipes only")
    {
        panel->drag_margin = 0;
        send_pointer(host, press, {398, 150});
        send_pointer(host, motion, {330, 150});
        send_pointer(host, release, {330, 150});
        REQUIRE_FALSE(panel->visible);

        panel->open();
        service.advance(std::chrono::milliseconds{200});
        REQUIRE(panel->opened);
        send_pointer(host, press, {310, 150}, 600);
        send_pointer(host, motion, {380, 150}, 1000);
        send_pointer(host, release, {380, 150}, 1100);
        service.advance(std::chrono::milliseconds{200});
        REQUIRE_FALSE(panel->visible);
    }

    SECTION("outside release and Escape respect interactive")
    {
        panel->interactive = false;
        panel->open();
        service.advance(std::chrono::milliseconds{200});
        REQUIRE(panel->opened);

        key_event escape{};
        escape.key = key_code::escape;
        host.send_key_event(escape);
        send_pointer(host, press, {200, 150});
        send_pointer(host, release, {200, 150});
        REQUIRE(panel->opened);

        panel->interactive = true;
        send_pointer(host, press, {200, 20});
        send_pointer(host, release, {200, 20});
        REQUIRE(panel->opened);
        send_pointer(host, press, {200, 150});
        REQUIRE(panel->opened);
        send_pointer(host, release, {200, 150});
        REQUIRE_FALSE(panel->opened);
        REQUIRE(panel->visible);
        service.advance(std::chrono::milliseconds{200});
        REQUIRE_FALSE(panel->visible);

        panel->open();
        service.advance(std::chrono::milliseconds{200});
        escape.accepted = false;
        host.send_key_event(escape);
        REQUIRE_FALSE(panel->opened);
    }
}

TEST_CASE("A modal Drawer without dimming blocks input outside its band",
          "[drawer]")
{
    runtime service;
    scene host{service, 400, 300};
    auto action = host.content_item()->add<button>();
    action->x = 10;
    action->y = 10;
    action->width = 80;
    action->height = 36;
    int clicks = 0;
    action->clicked += [&] { ++clicks; };

    auto panel = host.content_item()->add<drawer>();
    panel->width = 100;
    panel->height = 120;
    SECTION("drawer on the right, below the button")
    {
        panel->edge = drawer::right_edge;
        panel->y = 100;
    }
    SECTION("drawer on the bottom, to the right of the button")
    {
        panel->edge = drawer::bottom_edge;
        panel->x = 180;
    }
    const auto click = [&host] {
        send_pointer(host, pointer_event_type::press, {30, 30});
        send_pointer(host, pointer_event_type::release, {30, 30});
    };

    panel->open();
    service.advance(std::chrono::milliseconds{200});
    REQUIRE(panel->opened);

    click();
    REQUIRE(panel->opened);
    REQUIRE(clicks == 1);

    panel->dim = false;
    click();
    REQUIRE_FALSE(panel->opened);
    REQUIRE(clicks == 1);
    service.advance(std::chrono::milliseconds{200});

    click();
    REQUIRE(clicks == 2);
    panel->open();
    service.advance(std::chrono::milliseconds{200});
    panel->dim = true;
    click();
    REQUIRE(panel->opened);
    REQUIRE(clicks == 3);
}

TEST_CASE("Drawer takes its implicit size from its single child and edge line",
          "[drawer]")
{
    // Measured with Qt Quick Controls 6.10: the Drawer padding is one pixel
    // on the inner edge, so an empty left drawer is 1 × 0.
    runtime service;
    scene host{service, 400, 300};
    auto panel = host.content_item()->add<drawer>();
    REQUIRE(*panel->implicit_width == 1);
    REQUIRE(*panel->implicit_height == 0);

    auto content = panel->add<rectangle>();
    content->implicit_width = 150;
    content->implicit_height = 300;
    REQUIRE(*panel->implicit_width == 151);
    REQUIRE(*panel->implicit_height == 300);

    host.theme = dark_theme();
    REQUIRE(*panel->implicit_width == 151);

    panel->height = 200;
    panel->open();
    service.advance(std::chrono::milliseconds{1000});
    REQUIRE(*panel->width == 151);
    REQUIRE(*panel->height == 200);
    REQUIRE(*panel->x == 0);

    panel->edge = drawer::top_edge;
    REQUIRE(*panel->implicit_width == 150);
    REQUIRE(*panel->implicit_height == 301);
}
