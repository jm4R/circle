#include <circle/controls/scroll_indicator.hpp>
#include <circle/theme.hpp>

#include <catch2/catch.hpp>

#include <type_traits>

using namespace circle;

TEST_CASE("scroll indicator has QML-shaped defaults")
{
    scroll_indicator indicator;

    REQUIRE_FALSE(indicator.active);
    REQUIRE(indicator.orientation == scroll_indicator::orientation_t::vertical);
    REQUIRE(indicator.position == Approx(0.0f));
    REQUIRE(indicator.size == Approx(0.0f));
    REQUIRE(indicator.minimum_size == Approx(0.0f));
    REQUIRE_FALSE(indicator.horizontal);
    REQUIRE(indicator.vertical);
    REQUIRE(indicator.visual_position == Approx(0.0f));
    REQUIRE(indicator.visual_size == Approx(0.0f));
    REQUIRE(indicator.implicit_width ==
            Approx(light_theme().slider_track_thickness));
    REQUIRE(indicator.implicit_height == Approx(0.0f));
    REQUIRE_FALSE(indicator.is_mouse_target());

    STATIC_REQUIRE_FALSE(
        std::is_assignable_v<decltype(indicator.visual_size), float>);
}

TEST_CASE("scroll indicator derives visual metrics from minimum size")
{
    scroll_indicator indicator;
    indicator.size = 0.2f;
    indicator.minimum_size = 0.3f;
    indicator.position = 0.4f;

    REQUIRE(indicator.visual_size == Approx(0.3f));
    REQUIRE(indicator.visual_position == Approx(0.35f));

    indicator.position = 0.9f;
    REQUIRE(indicator.visual_position == Approx(0.7f));

    indicator.size = 1.0f;
    REQUIRE(indicator.visual_size == Approx(1.0f));
    REQUIRE(indicator.visual_position == Approx(0.0f));
}

TEST_CASE("scroll indicator bounds invalid visual inputs")
{
    scroll_indicator indicator;
    indicator.size = -0.2f;
    indicator.minimum_size = 2.0f;
    indicator.position = -1.0f;

    REQUIRE(indicator.visual_size == Approx(1.0f));
    REQUIRE(indicator.visual_position == Approx(0.0f));
}

TEST_CASE("scroll indicator orientation updates derived state and size")
{
    scroll_indicator indicator;

    indicator.orientation = scroll_indicator::orientation_t::horizontal;

    REQUIRE(indicator.horizontal);
    REQUIRE_FALSE(indicator.vertical);
    REQUIRE(indicator.implicit_width == Approx(0.0f));
    REQUIRE(indicator.implicit_height ==
            Approx(light_theme().slider_track_thickness));
}
#include <circle/flickable.hpp>
#include <circle/runtime.hpp>

TEST_CASE("Attached ScrollIndicator follows viewport content and scrolling")
{
    circle::runtime host_runtime;
    circle::flickable content;
    content.width = 100;
    content.height = 80;
    content.content_width = 400;
    content.content_height = 200;
    auto horizontal = content.add<circle::scroll_indicator>();
    auto vertical = content.add<circle::scroll_indicator>();
    auto& attached = content.attached<circle::scroll_indicator_attached>();
    attached.horizontal = horizontal;
    attached.vertical = vertical;
    REQUIRE(*horizontal->size == Approx(.25));
    REQUIRE(*vertical->size == Approx(.4));
    content.content_x = 100;
    content.content_y = 40;
    REQUIRE(*horizontal->position == Approx(.25));
    REQUIRE(*vertical->position == Approx(.2));
    REQUIRE(*vertical->y == Approx(40));
    REQUIRE(vertical->active);
    host_runtime.advance(std::chrono::milliseconds{200});
    REQUIRE_FALSE(vertical->active);
    content.height = 100;
    REQUIRE(*vertical->size == Approx(.5));
    attached.vertical = circle::tracking_ptr<circle::scroll_indicator>{};
    content.content_y = 60;
    REQUIRE(*vertical->position == Approx(.2));
}
