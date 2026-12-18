#include <circle/rectangle.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("Rectangle unset corner radii follow radius")
{
    trackable<rectangle> value;
    value->radius = 12;
    REQUIRE(value->radius_top_left == 12.f);
    REQUIRE(value->radius_top_right == 12.f);
    REQUIRE(value->radius_bottom_right == 12.f);
    REQUIRE(value->radius_bottom_left == 12.f);

    value->radius = 28;
    REQUIRE(value->radius_top_left == 28.f);
    REQUIRE(value->radius_top_right == 28.f);
    REQUIRE(value->radius_bottom_right == 28.f);
    REQUIRE(value->radius_bottom_left == 28.f);
}

TEST_CASE("Rectangle explicit zero corner radii survive general radius changes")
{
    const int selected = GENERATE(0, 1, 2, 3);
    trackable<rectangle> value;
    property<unit>* corners[] = {
        &value->radius_top_left, &value->radius_top_right,
        &value->radius_bottom_right, &value->radius_bottom_left};
    *corners[selected] = 0;
    value->radius = 24;
    value->radius = 0;
    value->radius = 40;
    for (int index = 0; index < 4; ++index)
    {
        REQUIRE(**corners[index] == (index == selected ? 0.f : 40.f));
    }
}

TEST_CASE("Rectangle general radius preserves independent corner bindings")
{
    property<unit> corner_radius{7};
    trackable<rectangle> value;
    value->radius_top_left = BIND_EQ(corner_radius);
    value->radius = 20;
    REQUIRE(value->radius_top_left == 7.f);
    REQUIRE(value->radius_top_right == 20.f);

    corner_radius = 15;
    value->radius = 32;
    REQUIRE(value->radius_top_left == 15.f);
    REQUIRE(value->radius_top_right == 32.f);
}
