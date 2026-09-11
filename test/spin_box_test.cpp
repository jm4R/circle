#include <circle/spin_box.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("spin box normalizes range and formats its value")
{
    spin_box value;
    value.from = -10;
    value.to = 10;
    value.decimals = 2;
    value.value = 12.345;

    REQUIRE(value.value == Approx(10.0));
    REQUIRE(value.editor()->value == "10.00");
    REQUIRE_FALSE(value.increase_button()->enabled);
}

TEST_CASE("spin box steps, wraps and publishes user modifications")
{
    spin_box value;
    value.from = 0;
    value.to = 2;
    value.value = 2;
    value.wrap = true;
    double modified = -1;
    value.value_modified += [&](double next) { modified = next; };

    value.increase();
    REQUIRE(value.value == Approx(0.0));
    REQUIRE(modified == Approx(0.0));

    value.decrease();
    REQUIRE(value.value == Approx(2.0));
    REQUIRE(modified == Approx(2.0));
}

TEST_CASE("spin box commits valid editor text and repairs invalid text")
{
    spin_box value;
    value.decimals = 1;
    value.editor()->value = "42.26";
    value.editor()->editing_finished();
    REQUIRE(value.value == Approx(42.3));
    REQUIRE(value.editor()->value == "42.3");

    value.editor()->value = "not a number";
    value.editor()->editing_finished();
    REQUIRE(value.value == Approx(42.3));
    REQUIRE(value.editor()->value == "42.3");
}

TEST_CASE("spin box editable state and bounds update its children")
{
    spin_box value;
    value.editable = false;
    REQUIRE(value.editor()->read_only);

    value.value = 0;
    REQUIRE_FALSE(value.decrease_button()->enabled);
    REQUIRE(value.increase_button()->enabled);

    value.enabled = false;
    REQUIRE_FALSE(value.editor()->enabled);
    REQUIRE_FALSE(value.increase_button()->enabled);
}

TEST_CASE("spin box lays out full-height step buttons around its editor")
{
    spin_box value;
    value.width = 180;
    value.height = 36;

    REQUIRE(value.decrease_button()->x == Approx(0.0f));
    REQUIRE(value.decrease_button()->width == Approx(36.0f));
    REQUIRE(value.decrease_button()->height == Approx(36.0f));
    REQUIRE(value.editor()->x == Approx(40.0f));
    REQUIRE(value.editor()->width == Approx(100.0f));
    REQUIRE(value.increase_button()->x == Approx(144.0f));
    REQUIRE(value.increase_button()->width == Approx(36.0f));
    REQUIRE(value.increase_button()->height == Approx(36.0f));
}

TEST_CASE("spin box step symbols do not depend on font glyphs")
{
    spin_box value;

    REQUIRE(value.increase_button()->text->empty());
    REQUIRE(value.decrease_button()->text->empty());
}
