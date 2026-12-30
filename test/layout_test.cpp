#include <circle/item.hpp>
#include <circle/layout.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("layout attached metadata has QML-shaped defaults")
{
    trackable<item> value;

    REQUIRE(value->layout().alignment == align_none);
    REQUIRE_FALSE(value->layout().fill_width);
    REQUIRE_FALSE(value->layout().fill_height);
    REQUIRE(value->layout().minimum_width == Approx(-1));
    REQUIRE(value->layout().minimum_height == Approx(-1));
    REQUIRE(value->layout().preferred_width == Approx(-1));
    REQUIRE(value->layout().preferred_height == Approx(-1));
    REQUIRE(value->layout().maximum_width == Approx(-1));
    REQUIRE(value->layout().maximum_height == Approx(-1));
    REQUIRE(value->layout().margins == Approx(0));
    REQUIRE(value->layout().left_margin == Approx(-1));
    REQUIRE(value->layout().top_margin == Approx(-1));
    REQUIRE(value->layout().right_margin == Approx(-1));
    REQUIRE(value->layout().bottom_margin == Approx(-1));
    REQUIRE(value->layout().horizontal_stretch_factor == -1);
    REQUIRE(value->layout().vertical_stretch_factor == -1);
    REQUIRE(value->layout().row == -1);
    REQUIRE(value->layout().column == -1);
    REQUIRE(value->layout().row_span == 1);
    REQUIRE(value->layout().column_span == 1);
}

TEST_CASE("layout side margins fall back to the common margin")
{
    trackable<item> value;
    value->layout().margins = 6;

    REQUIRE(value->layout().effective_left_margin() == Approx(6));
    REQUIRE(value->layout().effective_top_margin() == Approx(6));
    REQUIRE(value->layout().effective_right_margin() == Approx(6));
    REQUIRE(value->layout().effective_bottom_margin() == Approx(6));

    value->layout().left_margin = 2;
    value->layout().bottom_margin = 9;
    REQUIRE(value->layout().effective_left_margin() == Approx(2));
    REQUIRE(value->layout().effective_top_margin() == Approx(6));
    REQUIRE(value->layout().effective_bottom_margin() == Approx(9));
}
