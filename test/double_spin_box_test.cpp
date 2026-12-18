#include <circle/controls/double_spin_box.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("double spin box uses QML floating-point defaults")
{
    trackable<double_spin_box> value;

    REQUIRE(value->from == Approx(0.0));
    REQUIRE(value->to == Approx(99.99));
    REQUIRE(value->value == Approx(0.0));
    REQUIRE(value->step_size == Approx(1.0));
    REQUIRE(value->decimals == 2);
    REQUIRE_FALSE(value->editable);
    REQUIRE_FALSE(value->wrap);
}

TEST_CASE("double spin box normalizes range and formats its value")
{
    trackable<double_spin_box> value;
    value->from = -10;
    value->to = 10;
    value->decimals = 2;
    value->value = 12.345;

    REQUIRE(value->value == Approx(10.0));
    REQUIRE(value->editor()->text == "10.00");
    REQUIRE_FALSE(value->increase_button()->enabled);
}

TEST_CASE("double spin box steps and wraps programmatically without user "
          "modifications")
{
    trackable<double_spin_box> value;
    value->from = 0;
    value->to = 2;
    value->value = 2;
    value->wrap = true;
    int modifications = 0;
    value->value_modified += [&] { ++modifications; };

    value->increase();
    REQUIRE(value->value == Approx(0.0));
    REQUIRE(modifications == 0);

    value->decrease();
    REQUIRE(value->value == Approx(2.0));
    REQUIRE(modifications == 0);
}

TEST_CASE("double spin box commits valid editor text and repairs invalid text")
{
    trackable<double_spin_box> value;
    value->decimals = 1;
    value->editor()->text = "42.26";
    value->editor()->editing_finished();
    REQUIRE(value->value == Approx(42.3));
    REQUIRE(value->editor()->text == "42.3");

    value->editor()->text = "not a number";
    value->editor()->editing_finished();
    REQUIRE(value->value == Approx(42.3));
    REQUIRE(value->editor()->text == "42.3");
}

TEST_CASE("double spin box editable state and bounds update its children")
{
    trackable<double_spin_box> value;
    value->editable = false;
    REQUIRE(value->editor()->read_only);

    value->value = 0;
    REQUIRE_FALSE(value->decrease_button()->enabled);
    REQUIRE(value->increase_button()->enabled);

    value->enabled = false;
    REQUIRE_FALSE(value->editor()->enabled);
    REQUIRE_FALSE(value->increase_button()->enabled);
}

TEST_CASE("double spin box lays out full-height step buttons around its editor")
{
    trackable<double_spin_box> value;
    value->width = 180;
    value->height = 36;

    REQUIRE(value->decrease_button()->x == Approx(0.0f));
    REQUIRE(value->decrease_button()->width == Approx(36.0f));
    REQUIRE(value->decrease_button()->height == Approx(36.0f));
    REQUIRE(value->editor()->x == Approx(40.0f));
    REQUIRE(value->editor()->width == Approx(100.0f));
    REQUIRE(value->increase_button()->x == Approx(144.0f));
    REQUIRE(value->increase_button()->width == Approx(36.0f));
    REQUIRE(value->increase_button()->height == Approx(36.0f));
}

TEST_CASE("double spin box step symbols do not depend on font glyphs")
{
    trackable<double_spin_box> value;

    REQUIRE(value->increase_button()->text->empty());
    REQUIRE(value->decrease_button()->text->empty());
}

TEST_CASE(
    "double spin box follows descending ranges when stepping and wrapping")
{
    trackable<double_spin_box> value;
    value->from = 1.0;
    value->to = 0.0;
    value->step_size = 0.25;
    value->value = 1.0;

    REQUIRE(value->increase_button()->enabled);
    REQUIRE_FALSE(value->decrease_button()->enabled);
    value->increase();
    REQUIRE(value->value == Approx(0.75));
    value->decrease();
    REQUIRE(value->value == Approx(1.0));

    value->value = 0.0;
    REQUIRE_FALSE(value->increase_button()->enabled);
    REQUIRE(value->decrease_button()->enabled);
    value->wrap = true;
    REQUIRE(value->increase_button()->enabled);
    value->increase();
    REQUIRE(value->value == Approx(1.0));
    value->decrease();
    REQUIRE(value->value == Approx(0.0));

    value->from = 0.0;
    value->to = 1.0;
    value->value = 0.0;
    value->increase();
    REQUIRE(value->value == Approx(0.25));
}
