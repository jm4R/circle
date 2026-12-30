#include <circle/column.hpp>
#include <circle/controls/control.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/embedded_view.hpp>
#include <circle/flickable.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/row_layout.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <type_traits>

using namespace circle;

static_assert(std::is_base_of_v<control, scroll_bar>);

TEST_CASE("scroll_bar publishes thickness and padding as its cross-axis size")
{
    auto bar = make_ptr<scroll_bar>();
    REQUIRE(bar->orientation == scroll_bar::vertical);
    REQUIRE(bar->thickness == 6);
    REQUIRE(bar->padding == 2);
    REQUIRE(bar->width == 10);
    REQUIRE(bar->height == 0);

    bar->thickness = 20;
    REQUIRE(bar->width == 24);
    bar->padding = 0;
    REQUIRE(bar->width == 20);

    bar->orientation = scroll_bar::horizontal;
    REQUIRE(bar->width == 0);
    REQUIRE(bar->height == 20);
}

TEST_CASE("scroll_area keeps its bars sized when thickness changes")
{
    auto area = make_ptr<scroll_area>();
    area->width = 200;
    area->height = 100;

    auto v_bar = area->vertical_scroll_bar();
    auto h_bar = area->horizontal_scroll_bar();

    REQUIRE(v_bar->width == 10);
    REQUIRE(v_bar->height == 100);
    REQUIRE(h_bar->height == 10);
    REQUIRE(h_bar->width == 200);

    v_bar->thickness = 16;
    REQUIRE(v_bar->width == 20);

    h_bar->thickness = 16;
    REQUIRE(h_bar->height == 20);
}

TEST_CASE("scroll_bar drags its thumb along the track inside its padding")
{
    embedded_view view;
    view.set_size(20, 104);
    auto bar = view.make_content<scroll_bar>();
    bar->height = 104;
    bar->size = 0.5f;

    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {5, 10};
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    REQUIRE(view.handle_event(press));
    REQUIRE(bar->position == 0.0f);

    pointer_event move = press;
    move.type = pointer_event_type::move;
    move.position = {5, 35};
    view.handle_event(move);
    REQUIRE(bar->position == Approx(0.25f).margin(0.001f));
}

TEST_CASE("scroll bar respects enabled state")
{
    auto bar = make_ptr<scroll_bar>();
    REQUIRE_FALSE(bar->is_mouse_target());
    bar->size = 0.5f;
    REQUIRE(bar->is_mouse_target());

    bar->enabled = false;
    REQUIRE_FALSE(bar->is_mouse_target());

    bar->enabled = true;
    REQUIRE(bar->is_mouse_target());
}

TEST_CASE("scroll bar keeps an active binding when pressing changes it")
{
    trackable<scroll_bar> bar;
    property<bool> source{false};
    bar->active = BIND_EQ(source);

    bar->pressed = true;
    REQUIRE(bar->active);
    bar->pressed = false;
    REQUIRE_FALSE(bar->active);
    source = true;
    REQUIRE(bar->active);
}

TEST_CASE("ScrollBar waits for touch movement or release before moving")
{
    runtime service;
    scene view{20, 104};
    auto bar = view.content_item()->add<scroll_bar>();
    bar->height = 104;
    bar->size = .2f;

    const auto send = [&](pointer_event_type type, float y,
                          pointer_device_type device =
                              pointer_device_type::touch) {
        pointer_event ev{};
        ev.type = type;
        ev.device = device;
        ev.position = {5, y};
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                         : mouse_buttons::left;
        view.send_pointer_event(ev);
    };

    SECTION("A touch tap uses its release position")
    {
        send(pointer_event_type::press, 92);
        REQUIRE(bar->pressed);
        REQUIRE(*bar->position == 0);
        send(pointer_event_type::release, 92);
        REQUIRE(*bar->position == Approx(.8f));
        REQUIRE_FALSE(bar->pressed);
    }

    SECTION("Dragging tracks the final point even without an extra move")
    {
        send(pointer_event_type::press, 52);
        REQUIRE(*bar->position == 0);
        send(pointer_event_type::move, 62);
        REQUIRE(*bar->position == Approx(.5f));
        send(pointer_event_type::release, 77);
        REQUIRE(*bar->position == Approx(.65f));
    }

    SECTION("A canceled touch without movement does not pan")
    {
        send(pointer_event_type::press, 92);
        view.cancel_pointer_sequence();
        REQUIRE(*bar->position == 0);
        REQUIRE_FALSE(bar->pressed);
    }

    SECTION("A mouse press still moves immediately")
    {
        send(pointer_event_type::press, 92, pointer_device_type::mouse);
        REQUIRE(*bar->position == Approx(.8f));
    }
}

TEST_CASE("scroll_area scrolls on wheel over its scroll bar")
{
    embedded_view view;
    view.set_size(200, 100);
    auto area = view.make_content<scroll_area>();
    area->width = 200;
    area->height = 100;
    area->content_height = 400;
    area->vertical_scroll_bar_policy = scroll_bar::always_on;

    wheel_event wheel;
    wheel.position = {196, 50};
    wheel.pixel_delta = {0, -30};
    REQUIRE(view.handle_event(wheel));
    REQUIRE(area->content_y == 30);
    REQUIRE(area->vertical_scroll_bar()->position > 0.0f);
}

TEST_CASE("scroll_area sizes its bars from automatically measured content")
{
    auto area = make_ptr<scroll_area>();
    area->width = 200;
    area->height = 100;
    auto content = area->add_content<item>();
    content->width = 150;
    content->height = 400;

    REQUIRE(area->content_height == 400);
    REQUIRE(area->vertical_scroll_bar()->size == Approx(0.25f));
    REQUIRE(area->horizontal_scroll_bar()->size == 1.0f);

    area->vertical_scroll_bar()->position = 0.5f;
    REQUIRE(area->content_y == 200);
}

TEST_CASE("scroll_area leaves the corner free when both bars show")
{
    auto area = make_ptr<scroll_area>();
    area->width = 200;
    area->height = 100;
    auto content = area->add_content<item>();
    content->width = 150;
    content->height = 400;

    auto v_bar = area->vertical_scroll_bar();
    auto h_bar = area->horizontal_scroll_bar();
    REQUIRE(v_bar->height == 100);
    REQUIRE(h_bar->width == 200);

    content->width = 600;
    REQUIRE(v_bar->height == 100 - *h_bar->height);
    REQUIRE(h_bar->width == 200 - *v_bar->width);

    content->height = 50;
    REQUIRE(h_bar->width == 200);
}

TEST_CASE("scroll_area takes its implicit size from its content size")
{
    auto area = make_ptr<scroll_area>();
    REQUIRE(area->implicit_width == 0);
    REQUIRE(area->implicit_height == 0);

    auto content = area->add_content<column>();
    auto line = content->add<rectangle>();
    line->implicit_width = 200;
    line->implicit_height = 30;
    content->ensure_polished();
    REQUIRE(area->implicit_width == 200);
    REQUIRE(area->implicit_height == 30);

    area->content_height = 500;
    REQUIRE(area->implicit_height == 500);
}

TEST_CASE("scroll_area keeps its view at zero size when it is negative")
{
    // Qt 6.10.3: the Flickable of a ScrollView is availableWidth x
    // availableHeight, never negative, so shrinking the view from -30 to 0
    // does not move the content back into bounds.
    auto area = make_ptr<scroll_area>();
    area->content_width = 200;
    area->content_height = 200;
    area->width = -30;
    area->height = -30;
    area->polish_tree();
    REQUIRE(area->flickable_item()->width == 0.0f);
    REQUIRE(area->flickable_item()->height == 0.0f);

    area->content_x = 220;
    area->content_y = 220;
    area->width = 0;
    area->height = 0;
    area->polish_tree();
    REQUIRE(area->content_x == 220.0f);
    REQUIRE(area->content_y == 220.0f);

    area->width = 120;
    area->height = 120;
    area->polish_tree();
    REQUIRE(area->content_x == 80.0f);
    REQUIRE(area->content_y == 80.0f);
}

TEST_CASE("scroll_area shares a row by its content size")
{
    // Measured in Qt 6.10: a RowLayout 300 wide with spacing 5, a filling
    // ScrollView around a 200 px wide Column and a filling 50 px Rectangle.
    auto row = make_ptr<row_layout>();
    row->width = 300;
    row->height = 50;
    row->spacing = 5;
    auto area = row->add<scroll_area>();
    area->layout().fill_width = true;
    auto content = area->add_content<column>();
    auto line = content->add<rectangle>();
    line->width = 200;
    line->height = 30;
    auto other = row->add<rectangle>();
    other->implicit_width = 50;
    other->implicit_height = 10;
    other->layout().fill_width = true;

    row->polish_tree();

    REQUIRE(area->width == 236);
    REQUIRE(other->x == 241);
}

TEST_CASE("scroll_area keeps the wheel from an enclosing flickable")
{
    // Measured in Qt 6.10: a ScrollView in a Flickable takes every wheel
    // event, also at the end of its content, unless wheelEnabled is false;
    // then it neither scrolls nor stops the wheel.
    embedded_view view;
    view.set_size(200, 300);
    auto outer = view.make_content<flickable>();
    outer->width = 200;
    outer->height = 300;
    outer->content_height = 600;
    auto area = outer->add<scroll_area>();
    area->y = 50;
    area->width = 200;
    area->height = 100;
    auto content = area->add_content<item>();
    content->width = 200;
    content->height = 200;

    const auto wheel_down = [&] {
        wheel_event wheel;
        wheel.position = {100, 100};
        wheel.pixel_delta = {0, -60};
        return view.handle_event(wheel);
    };
    REQUIRE(wheel_down());
    REQUIRE(area->content_y == 60);
    REQUIRE(wheel_down());
    REQUIRE(area->content_y == 100);
    REQUIRE(wheel_down());
    REQUIRE(area->content_y == 100);
    REQUIRE(outer->content_y == 0);

    area->wheel_enabled = false;
    area->content_y = 0;
    REQUIRE(wheel_down());
    REQUIRE(area->content_y == 0);
    REQUIRE(outer->content_y == 60);
}

TEST_CASE("scroll_area keeps content position bindings when its view moves")
{
    embedded_view view;
    view.set_size(200, 200);
    property<unit> source_x{0};
    property<unit> source_y{0};
    auto area = view.make_content<scroll_area>();
    area->width = 100;
    area->height = 100;
    area->content_width = 300;
    area->content_height = 400;
    area->content_x = BIND_EQ(source_x);
    area->content_y = BIND_EQ(source_y);
    const auto follows = [&](unit x, unit y) {
        source_x = x;
        source_y = y;
        return *area->content_x == x && *area->content_y == y &&
               *area->flickable_item()->content_x == x &&
               *area->flickable_item()->content_y == y;
    };

    source_x = 190;
    source_y = 290;
    area->width = 150;
    area->height = 150;
    REQUIRE(*area->content_x == 150);
    REQUIRE(*area->content_y == 250);
    REQUIRE(follows(20, 30));

    wheel_event wheel;
    wheel.position = {50, 50};
    wheel.pixel_delta = {0, -40};
    REQUIRE(view.handle_event(wheel));
    REQUIRE(*area->content_y == 70);
    REQUIRE(follows(10, 60));

    area->vertical_scroll_bar()->position = 0.5f;
    REQUIRE(*area->content_y == 200);
    REQUIRE(follows(40, 20));
}

TEST_CASE("scroll_bar keeps a position binding when it is dragged or resized")
{
    embedded_view view;
    view.set_size(20, 104);
    property<float> source{0.0f};
    auto bar = view.make_content<scroll_bar>();
    bar->height = 104;
    bar->size = 0.5f;
    bar->position = BIND_EQ(source);

    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {5, 10};
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    REQUIRE(view.handle_event(press));
    pointer_event move = press;
    move.type = pointer_event_type::move;
    move.position = {5, 35};
    view.handle_event(move);
    pointer_event release = move;
    release.type = pointer_event_type::release;
    release.buttons = mouse_buttons::none;
    view.handle_event(release);
    REQUIRE(*bar->position == Approx(0.25f).margin(0.001f));
    source = 0.1f;
    REQUIRE(*bar->position == Approx(0.1f));

    source = 0.7f;
    bar->size = 0.8f;
    REQUIRE(*bar->position == Approx(0.2f));
    source = 0.3f;
    REQUIRE(*bar->position == Approx(0.3f));

    bar->size = 0.5f;
    REQUIRE(*bar->position == Approx(0.3f));
    source = -0.3f;
    bar->size = 0.7f;
    REQUIRE(*bar->position == Approx(-0.3f));
    bar->size = 1.5f;
    REQUIRE(*bar->size == 1.0f);
    REQUIRE(*bar->position == Approx(-0.3f));
    source = 0.5f;
    bar->size = 0.25f;
    REQUIRE(*bar->position == Approx(0.5f));
    bar->size = 2.0f;
    REQUIRE(*bar->size == 1.0f);
    REQUIRE(*bar->position == 0.0f);
}
