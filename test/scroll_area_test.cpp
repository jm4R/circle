#include <circle/controls/control.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/embedded_view.hpp>

#include <catch2/catch.hpp>

#include <type_traits>

using namespace circle;

static_assert(std::is_base_of_v<control, scroll_bar>);

TEST_CASE("scroll_bar publishes thickness as its cross-axis implicit size")
{
    auto bar = make_ptr<scroll_bar>();
    REQUIRE(bar->orientation == scroll_bar::vertical);
    REQUIRE(bar->width == 8);
    REQUIRE(bar->height == 0);

    bar->thickness = 20;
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

    REQUIRE(v_bar->width == 8);
    REQUIRE(v_bar->height == 100);
    REQUIRE(h_bar->height == 8);
    REQUIRE(h_bar->width == 200);

    v_bar->thickness = 16;
    REQUIRE(v_bar->width == 16);

    h_bar->thickness = 16;
    REQUIRE(h_bar->height == 16);
}

TEST_CASE("scroll bar respects enabled state")
{
    auto bar = make_ptr<scroll_bar>();
    REQUIRE(bar->is_mouse_target());

    bar->enabled = false;
    REQUIRE_FALSE(bar->is_mouse_target());

    bar->enabled = true;
    REQUIRE(bar->is_mouse_target());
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
