#include <circle/controls/scroll_area.hpp>
#include <circle/flickable.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/render_target.hpp>

#include <circle/event.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>

using namespace circle;

namespace {

class test_flickable : public flickable
{
public:
    void press(float x, float y)
    {
        send_pointer(pointer_event_type::press, x, y);
    }

    void move(float x, float y)
    {
        send_pointer(pointer_event_type::move, x, y);
    }

    void release() { send_pointer(pointer_event_type::release, 0, 0); }

    void wheel(float x, float y)
    {
        event ev;
        ev.type = event_type::wheel;
        ev.wheel.angle_delta = {x, y};
        on_event(ev);
    }

private:
    void send_pointer(pointer_event_type type, float x, float y)
    {
        event ev;
        ev.type = event_type::pointer;
        ev.pointer.type = type;
        ev.pointer.position = {x, y};
        ev.pointer.button = mouse_button::left;
        ev.pointer.buttons = type == pointer_event_type::release
                                 ? mouse_buttons::none
                                 : mouse_buttons::left;
        on_event(ev);
    }
};

ptr<test_flickable> make_view(unit w, unit h, unit cw, unit ch)
{
    auto f = make_ptr<test_flickable>();
    f->width = w;
    f->height = h;
    f->content_width = cw;
    f->content_height = ch;
    return f;
}

} // namespace

TEST_CASE("flickable drag pans both axes")
{
    auto f = make_view(100, 100, 300, 300);

    f->press(50.0f, 50.0f);
    f->move(30.0f, 30.0f);

    REQUIRE(f->content_x == 20);
    REQUIRE(f->content_y == 20);

    f->release();
    f->move(10.0f, 10.0f);

    REQUIRE(f->content_x == 20);
    REQUIRE(f->content_y == 20);
}

TEST_CASE("flickable drag clamps to content bounds")
{
    auto f = make_view(100, 100, 250, 250);

    f->press(200.0f, 200.0f);
    f->move(50.0f, 50.0f);

    REQUIRE(f->content_x == 150);
    REQUIRE(f->content_y == 150);

    f->move(500.0f, 500.0f);

    REQUIRE(f->content_x == 0);
    REQUIRE(f->content_y == 0);
}

TEST_CASE("flickable vertical wheel scrolls vertically")
{
    auto f = make_view(100, 100, 100, 300);

    f->wheel(0.0f, -1.0f);

    REQUIRE(f->content_x == 0);
    REQUIRE(f->content_y == 40);
}

TEST_CASE("flickable maps vertical wheel to horizontal when only horizontal "
          "scroll is possible")
{
    auto f = make_view(100, 100, 300, 100);

    f->wheel(0.0f, -1.0f);

    REQUIRE(f->content_x == 40);
    REQUIRE(f->content_y == 0);
}

TEST_CASE("Flickable keeps content position bindings through resize fix-up")
{
    // Measured in Qt 6.10: contentX: source.x stays bound after a width
    // change moves it back into bounds, and only the resized axis is fixed.
    property<unit> source{1000};
    auto f = make_view(100, 100, 400, 400);
    f->content_x = BIND_EQ(source);
    f->content_y = BIND_EQ(source);

    f->width = 120;

    REQUIRE(*f->content_x == 280);
    REQUIRE(*f->content_y == 1000);

    source = 30;

    REQUIRE(*f->content_x == 30);
    REQUIRE(*f->content_y == 30);
}

TEST_CASE("Flickable keeps content position bindings when dragged or wheeled")
{
    // Measured in Qt 6.10: dragging or wheeling a Flickable with a bound
    // contentX/contentY moves it, and the binding still applies afterwards.
    property<unit> source{10};
    auto f = make_view(100, 100, 400, 400);
    f->content_x = BIND_EQ(source);
    f->content_y = BIND_EQ(source);

    f->press(80.0f, 80.0f);
    f->move(40.0f, 40.0f);
    f->release();
    REQUIRE(*f->content_y == 50);
    source = 15;
    REQUIRE(*f->content_x == 15);
    REQUIRE(*f->content_y == 15);

    f->wheel(0.0f, -1.0f);
    REQUIRE(*f->content_y == 55);
    source = 25;
    REQUIRE(*f->content_x == 25);
    REQUIRE(*f->content_y == 25);
}

TEST_CASE("A non-interactive flickable leaves the wheel to its parent")
{
    // Measured in Qt 6.10: a Flickable with interactive false does not
    // scroll on the wheel, and an enclosing Flickable takes the event.
    runtime host;
    scene view{200, 300};
    auto outer = view.content_item()->add<flickable>();
    outer->width = 200;
    outer->height = 300;
    outer->content_height = 600;
    auto inner = outer->add<flickable>();
    inner->width = 200;
    inner->height = 100;
    inner->content_height = 300;
    inner->interactive = false;

    wheel_event wheel;
    wheel.position = {100, 50};
    wheel.angle_delta = {0, -1};
    view.send_wheel_event(wheel);
    REQUIRE(wheel.accepted);
    REQUIRE(*inner->content_y == 0);
    REQUIRE(*outer->content_y == Approx(40));
}

namespace {
class hit_item : public item
{
public:
    bool is_mouse_target() const override { return true; }
};
} // namespace

TEST_CASE("find_mouse_target accounts for flickable content offset")
{
    auto f = make_view(100, 100, 300, 300);

    auto child = make_ptr<hit_item>();
    f->add(child);
    child->x = 150;
    child->y = 150;
    child->width = 20;
    child->height = 20;

    f->content_x = 140;
    f->content_y = 140;
    // child visually at (10,10)-(30,30) inside the flickable's viewport

    REQUIRE(f->find_mouse_target(20, 20) == child.get());
    // (80,80) misses the child but still hits the flickable itself, which
    // is always a mouse target so dragging works anywhere in its viewport.
    REQUIRE(f->find_mouse_target(80, 80) == f.get());
}

TEST_CASE("map_to_window accounts for flickable content offset")
{
    auto root = make_ptr<item>();
    auto f = make_ptr<flickable>();
    f->x = 10;
    f->y = 20;
    f->width = 100;
    f->height = 100;
    f->content_width = 300;
    f->content_height = 300;
    f->content_x = 100;
    f->content_y = 50;
    root->add(f);

    auto child = make_ptr<item>();
    child->x = 150;
    child->y = 90;
    f->add(child);

    const auto window_point = child->map_to_window(2, 3);
    REQUIRE(window_point.first == Approx(62.0f));
    REQUIRE(window_point.second == Approx(63.0f));
    const auto local_point =
        child->map_to_local(window_point.first, window_point.second);
    REQUIRE(local_point.first == Approx(2.0f));
    REQUIRE(local_point.second == Approx(3.0f));
}

TEST_CASE("Flickable cancels the active drag when made non-interactive")
{
    runtime host;
    scene view{200, 200};
    auto area = view.content_item()->add<flickable>();
    area->width = 200;
    area->height = 200;
    area->content_height = 1000;
    int ended = 0;
    area->movement_ended += [&] { ++ended; };

    const auto send = [&](pointer_event_type type, float y, unsigned time) {
        pointer_event event{};
        event.type = type;
        event.position = {100, y};
        event.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        event.buttons = type == pointer_event_type::release
                            ? mouse_buttons::none
                            : mouse_buttons::left;
        event.timestamp = std::uint64_t{time} * 1'000'000;
        view.send_pointer_event(event);
    };

    send(pointer_event_type::press, 150, 1000);
    send(pointer_event_type::move, 110, 1020);
    REQUIRE(area->dragging);
    REQUIRE(area->content_y == Approx(40));

    SECTION("interactive changes during a drag")
    {
        area->interactive = false;
        REQUIRE_FALSE(area->dragging);
        REQUIRE_FALSE(area->moving);
        REQUIRE(area->vertical_velocity == 0);
        send(pointer_event_type::move, 75, 1040);
        send(pointer_event_type::release, 75, 1041);
        REQUIRE_FALSE(area->flicking);
        REQUIRE(area->content_y == Approx(40));
        REQUIRE(ended == 1);
    }

    SECTION("the scene cancels the grabbed pointer")
    {
        view.cancel_pointer_sequence();
        REQUIRE_FALSE(area->dragging);
        REQUIRE_FALSE(area->moving);
        REQUIRE(area->vertical_velocity == 0);
        REQUIRE(ended == 1);
    }

    SECTION("existing momentum continues after interactive becomes false")
    {
        send(pointer_event_type::release, 110, 1021);
        REQUIRE(area->flicking);
        area->interactive = false;
        REQUIRE(area->moving);
        REQUIRE(area->flicking);
        host.advance(std::chrono::milliseconds{100});
        REQUIRE(area->content_y > 40);
        REQUIRE(ended == 0);
    }
}

TEST_CASE("Flickable flicks with deceleration after a fast drag")
{
    runtime host;
    scene view{200, 200};
    auto area = view.content_item()->add<flickable>();
    area->width = 200;
    area->height = 200;
    area->content_height = 5000;
    int started = 0;
    int ended = 0;
    area->flick_started += [&] { ++started; };
    area->movement_ended += [&] { ++ended; };

    const auto send = [&](pointer_event_type type, float y,
                          std::uint64_t milliseconds) {
        pointer_event ev;
        ev.type = type;
        ev.position = {100, y};
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                         : mouse_buttons::left;
        ev.timestamp = milliseconds * 1'000'000;
        view.send_pointer_event(ev);
    };
    send(pointer_event_type::press, 180, 1000);
    REQUIRE(*area->moving);
    REQUIRE(*area->dragging);
    send(pointer_event_type::move, 160, 1010);
    send(pointer_event_type::move, 140, 1020);
    send(pointer_event_type::move, 120, 1030);
    REQUIRE(*area->content_y == Approx(60));
    REQUIRE(*area->vertical_velocity == Approx(-2000));
    send(pointer_event_type::release, 120, 1030);
    REQUIRE_FALSE(*area->dragging);
    REQUIRE(*area->flicking);
    REQUIRE(started == 1);

    // 2000 px/s at 1500 px/s² travels 1333 px in 1.33 s.
    host.advance(std::chrono::milliseconds{667});
    REQUIRE(*area->content_y > 900);
    host.advance(std::chrono::milliseconds{700});
    REQUIRE(*area->content_y == Approx(60 + 4000.0f / 3).margin(1));
    REQUIRE_FALSE(*area->flicking);
    REQUIRE_FALSE(*area->moving);
    REQUIRE(ended == 1);

    area->maximum_flick_velocity = 10000;
    area->flick(0, -5000);
    REQUIRE(*area->flicking);
    host.advance(std::chrono::milliseconds{5000});
    REQUIRE(*area->content_y == Approx(4800));

    area->flick(0, 2000);
    host.advance(std::chrono::milliseconds{100});
    area->cancel_flick();
    const auto stopped = *area->content_y;
    host.advance(std::chrono::milliseconds{500});
    REQUIRE(*area->content_y == stopped);
    REQUIRE_FALSE(*area->moving);
}

TEST_CASE("Flickable scrolls under a mouse_area without a wheel handler")
{
    runtime host;
    scene view{200, 200};
    auto area = view.content_item()->add<flickable>();
    area->width = 200;
    area->height = 200;
    area->content_height = 1000;
    auto clickable = area->add<mouse_area>();
    clickable->width = 200;
    clickable->height = 1000;

    wheel_event wheel;
    wheel.position = {100, 100};
    wheel.angle_delta = {0, -1};
    view.send_wheel_event(wheel);
    REQUIRE(wheel.accepted);
    REQUIRE(*area->content_y == Approx(40));

    int handled = 0;
    clickable->wheel += [&](wheel_event&) { ++handled; };
    wheel.accepted = false;
    view.send_wheel_event(wheel);
    REQUIRE(handled == 1);
    REQUIRE(wheel.accepted);
    REQUIRE(*area->content_y == Approx(40));
}

TEST_CASE("Flickable respects bounds that change during a flick")
{
    using namespace std::chrono_literals;
    runtime host;
    scene view{400, 300};
    auto area = view.content_item()->add<flickable>();
    area->width = 400;
    area->height = 300;
    area->content_width = 2200;
    area->content_height = 2200;
    int ended = 0;
    area->flick_ended += [&] { ++ended; };

    area->flick(-1800, -1800);
    host.advance(100ms);
    REQUIRE(*area->flicking);
    REQUIRE(*area->content_x > 0);

    SECTION("Content stops overflowing on one axis")
    {
        area->content_width = 360;
        REQUIRE(*area->content_x == 0);
        const auto previous_y = *area->content_y;
        host.advance(100ms);
        REQUIRE(*area->content_x == 0);
        REQUIRE(*area->content_y > previous_y);
        REQUIRE(*area->flicking);
        REQUIRE(ended == 0);
    }

    SECTION("Viewport growth brings both ends closer")
    {
        area->width = 1850;
        area->height = 1850;
        host.advance(200ms);
        REQUIRE(*area->content_x == Approx(350));
        REQUIRE(*area->content_y == Approx(350));
        REQUIRE_FALSE(*area->flicking);
        REQUIRE(ended == 1);
    }

    const auto limit_x = *area->content_width - *area->width;
    host.advance(1500ms);
    REQUIRE(*area->content_x == Approx(std::max(0.0f, limit_x)));
    REQUIRE_FALSE(*area->flicking);
    REQUIRE_FALSE(*area->moving);
    REQUIRE(ended == 1);
}

TEST_CASE("Flickable clips only on request while ScrollArea always does")
{
    // Defaults measured with Qt Quick 6.10.3.
    runtime host_runtime;
    scene view{100, 60};
    item_ptr content_host;
    bool clipped = false;
    SECTION("flickable")
    {
        auto value = view.content_item()->add<flickable>();
        REQUIRE_FALSE(value->clip);
        value->width = value->height = 40;
        content_host = value;
        SECTION("by default") {}
        SECTION("with clip")
        {
            value->clip = true;
            clipped = true;
        }
    }
    SECTION("scroll area")
    {
        auto value = view.content_item()->add<scroll_area>();
        REQUIRE_FALSE(value->clip);
        REQUIRE(value->flickable_item()->clip);
        value->width = value->height = 40;
        content_host = value->flickable_item();
        clipped = true;
    }
    auto wide = content_host->add<rectangle>();
    wide->width = 80;
    wide->height = 20;
    wide->color = color{0x000000};

    raster_target target{100, 60, 1};
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    const auto alpha = [&](int x, int y) {
        return static_cast<const std::uint8_t*>(
            target.pixels())[y * target.row_bytes() + x * 4 + 3];
    };
    REQUIRE(alpha(20, 5) == 255);
    REQUIRE(alpha(60, 5) == (clipped ? 0 : 255));
}
