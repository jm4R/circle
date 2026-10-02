#include <catch2/catch.hpp>

#include <circle/embedded_view.hpp>
#include <circle/mouse_area.hpp>
#include <circle/number_animation.hpp>
#include <circle/rectangle.hpp>
#include "embedded_view_test_access.hpp"

#include <chrono>

using namespace circle;
using namespace std::chrono_literals;

TEST_CASE("Embedded view composes runtime scene input and raster rendering",
          "[embedded-view]")
{
    embedded_view view;
    view.set_size(64, 48, 2);
    embedded_view_test_access::use_raster(view, 128, 96, 2);

    auto background = view.make_content<rectangle>();
    background->width = 64;
    background->height = 48;
    background->color = red;
    auto input = background->add<mouse_area>();
    input->width = 64;
    input->height = 48;

    pointer_event press;
    press.type = pointer_event_type::press;
    press.id = 1;
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    press.position = {20, 10};
    REQUIRE(view.handle_event(press));
    REQUIRE(press.accepted);
    REQUIRE(input->pressed);

    view.update(16ms);
    REQUIRE(view.render({render_background::transparent}) ==
            render_result::rendered);
    REQUIRE_FALSE(view.update_pending());
    REQUIRE(view.render({render_background::transparent}) ==
            render_result::rendered);
}

TEST_CASE("Embedded views advance independent runtimes", "[embedded-view]")
{
    embedded_view first;
    embedded_view second;
    property<unit> first_value{0};
    property<unit> second_value{0};
    auto first_animation = first.invoke(
        [&] { return make_ptr<number_animation>(first_value); });
    auto second_animation = second.invoke(
        [&] { return make_ptr<number_animation>(second_value); });
    first_animation->to = 10;
    second_animation->to = 20;
    first_animation->duration = 100;
    second_animation->duration = 100;
    first_animation->start();
    second_animation->start();

    first.update(50ms);
    second.update(25ms);
    REQUIRE(*first_value == Approx(5));
    REQUIRE(*second_value == Approx(5));
}
