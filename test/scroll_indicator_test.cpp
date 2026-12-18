#include <circle/controls/scroll_indicator.hpp>
#include <circle/scene.hpp>
#include <circle/theme.hpp>

#include <catch2/catch.hpp>

#include <type_traits>

using namespace circle;

TEST_CASE("scroll indicator has QML-shaped defaults")
{
    trackable<scroll_indicator> indicator;

    REQUIRE_FALSE(indicator->active);
    REQUIRE(indicator->orientation ==
            scroll_indicator::orientation_t::vertical);
    REQUIRE(indicator->position == Approx(0.0f));
    REQUIRE(indicator->size == Approx(0.0f));
    REQUIRE(indicator->minimum_size == Approx(0.0f));
    REQUIRE_FALSE(indicator->horizontal);
    REQUIRE(indicator->vertical);
    REQUIRE(indicator->visual_position == Approx(0.0f));
    REQUIRE(indicator->visual_size == Approx(0.0f));
    REQUIRE(indicator->implicit_width ==
            Approx(light_theme().slider_track_thickness));
    REQUIRE(indicator->implicit_height == Approx(0.0f));
    REQUIRE_FALSE(indicator->is_mouse_target());

    STATIC_REQUIRE_FALSE(
        std::is_assignable_v<decltype(indicator->visual_size), float>);
}

TEST_CASE("scroll indicator derives visual metrics from minimum size")
{
    trackable<scroll_indicator> indicator;
    indicator->size = 0.2f;
    indicator->minimum_size = 0.3f;
    indicator->position = 0.4f;

    REQUIRE(indicator->visual_size == Approx(0.3f));
    REQUIRE(indicator->visual_position == Approx(0.35f));

    indicator->position = 0.9f;
    REQUIRE(indicator->visual_position == Approx(0.7f));

    indicator->position = 0.0f;
    indicator->size = 1.0f;
    REQUIRE(indicator->visual_size == Approx(1.0f));
    REQUIRE(indicator->visual_position == Approx(0.0f));
}

TEST_CASE(
    "ScrollIndicator shortens at either edge when its position overshoots")
{
    trackable<scroll_indicator> indicator;
    indicator->size = .28f;
    indicator->minimum_size = .1f;

    indicator->position = -.1f;
    REQUIRE(indicator->visual_position == Approx(0));
    REQUIRE(indicator->visual_size == Approx(.18));

    indicator->position = .82f;
    REQUIRE(indicator->visual_position == Approx(.82));
    REQUIRE(indicator->visual_size == Approx(.18));

    indicator->minimum_size = .22f;
    REQUIRE(indicator->visual_position == Approx(.78));
    REQUIRE(indicator->visual_size == Approx(.22));

    indicator->position = .72f;
    REQUIRE(indicator->visual_position == Approx(.72));
    REQUIRE(indicator->visual_size == Approx(.28));
}

TEST_CASE("scroll indicator bounds invalid visual inputs")
{
    trackable<scroll_indicator> indicator;
    indicator->size = -0.2f;
    indicator->minimum_size = 2.0f;
    indicator->position = -1.0f;

    REQUIRE(indicator->visual_size == Approx(1.0f));
    REQUIRE(indicator->visual_position == Approx(0.0f));
}

TEST_CASE("scroll indicator orientation updates derived state and size")
{
    trackable<scroll_indicator> indicator;

    indicator->orientation = scroll_indicator::orientation_t::horizontal;

    REQUIRE(indicator->horizontal);
    REQUIRE_FALSE(indicator->vertical);
    REQUIRE(indicator->implicit_width == Approx(0.0f));
    REQUIRE(indicator->implicit_height ==
            Approx(light_theme().slider_track_thickness));
}
#include <circle/flickable.hpp>
#include <circle/runtime.hpp>

TEST_CASE("Attached ScrollIndicator follows viewport content and scrolling")
{
    circle::runtime host_runtime;
    trackable<circle::flickable> content;
    content->width = 100;
    content->height = 80;
    content->content_width = 400;
    content->content_height = 200;
    auto horizontal = content->add<circle::scroll_indicator>();
    auto vertical = content->add<circle::scroll_indicator>();
    auto& attached = content->attached<circle::scroll_indicator_attached>();
    attached.horizontal = horizontal;
    attached.vertical = vertical;
    REQUIRE(*horizontal->size == Approx(.25));
    REQUIRE(*vertical->size == Approx(.4));
    content->content_x = 100;
    content->content_y = 40;
    REQUIRE(*horizontal->position == Approx(.25));
    REQUIRE(*vertical->position == Approx(.2));
    REQUIRE(*vertical->y == Approx(40));
    REQUIRE(vertical->active);
    host_runtime.advance(std::chrono::milliseconds{200});
    REQUIRE_FALSE(vertical->active);
    content->height = 100;
    REQUIRE(*vertical->size == Approx(.5));
    attached.vertical = circle::tracking_ptr<circle::scroll_indicator>{};
    content->content_y = 60;
    REQUIRE(*vertical->position == Approx(.2));
}

TEST_CASE("Attached ScrollIndicator stays active during a stationary drag")
{
    runtime host_runtime;
    scene view{200, 150};
    auto content = view.content_item()->add<flickable>();
    content->width = 200;
    content->height = 150;
    content->content_width = 600;
    content->content_height = 450;
    content->maximum_flick_velocity = 0;
    auto horizontal = content->add<scroll_indicator>();
    auto vertical = content->add<scroll_indicator>();
    auto& attached = content->attached<scroll_indicator_attached>();
    attached.horizontal = horizontal;
    attached.vertical = vertical;
    pointer_event pointer;
    pointer.type = pointer_event_type::press;
    pointer.position = {100, 100};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    view.send_pointer_event(pointer);
    pointer.type = pointer_event_type::move;
    pointer.position = {70, 70};
    view.send_pointer_event(pointer);
    REQUIRE(content->moving);
    REQUIRE(content->dragging);
    REQUIRE(horizontal->active);
    REQUIRE(vertical->active);
    host_runtime.advance(std::chrono::milliseconds{500});
    REQUIRE(horizontal->active);
    REQUIRE(vertical->active);
    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    view.send_pointer_event(pointer);
    REQUIRE_FALSE(content->moving);
    REQUIRE_FALSE(horizontal->active);
    REQUIRE_FALSE(vertical->active);
}
