#include <circle/controls/spin_box.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("spin box uses QML integer defaults")
{
    spin_box value;

    REQUIRE(value.from == 0);
    REQUIRE(value.to == 99);
    REQUIRE(value.value == 0);
    REQUIRE(value.step_size == 1);
    REQUIRE_FALSE(value.editable);
    REQUIRE_FALSE(value.wrap);
}

TEST_CASE("spin box normalizes its integer range and formats its value")
{
    spin_box value;
    value.from = -10;
    value.to = 10;
    value.value = 12;

    REQUIRE(value.value == 10);
    REQUIRE(value.editor()->text == "10");
    REQUIRE_FALSE(value.increase_button()->enabled);
}

TEST_CASE("spin box steps, wraps and publishes user modifications")
{
    spin_box value;
    value.from = 0;
    value.to = 2;
    value.value = 2;
    value.wrap = true;
    int modifications = 0;
    value.value_modified += [&] { ++modifications; };

    value.increase();
    REQUIRE(value.value == 0);
    REQUIRE(modifications == 1);

    value.decrease();
    REQUIRE(value.value == 2);
    REQUIRE(modifications == 2);
}

TEST_CASE("spin box commits valid editor text and repairs invalid text")
{
    spin_box value;
    value.editor()->text = "42";
    value.editor()->editing_finished();
    REQUIRE(value.value == 42);
    REQUIRE(value.editor()->text == "42");

    value.editor()->text = "not a number";
    value.editor()->editing_finished();
    REQUIRE(value.value == 42);
    REQUIRE(value.editor()->text == "42");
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

TEST_CASE("spin box follows descending ranges when stepping and wrapping")
{
    spin_box value;
    value.from = 100;
    value.to = 0;
    value.step_size = 10;
    value.value = 100;

    REQUIRE(value.increase_button()->enabled);
    REQUIRE_FALSE(value.decrease_button()->enabled);
    value.increase();
    REQUIRE(value.value == 90);
    value.decrease();
    REQUIRE(value.value == 100);

    value.value = 0;
    REQUIRE_FALSE(value.increase_button()->enabled);
    REQUIRE(value.decrease_button()->enabled);
    value.wrap = true;
    REQUIRE(value.increase_button()->enabled);
    value.increase();
    REQUIRE(value.value == 100);
    value.decrease();
    REQUIRE(value.value == 0);

    value.from = 0;
    value.to = 100;
    value.value = 0;
    value.increase();
    REQUIRE(value.value == 10);
}
