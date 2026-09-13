#include <circle/controls/text_field.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("text field synchronizes its public text with the editor")
{
    text_field field;
    field.text = "Circle";
    REQUIRE(field.editor()->value == "Circle");

    field.editor()->value = "Skia";
    REQUIRE(field.text == "Skia");
}

TEST_CASE("text field forwards read-only state and editing signal")
{
    text_field field;
    field.read_only = true;
    REQUIRE(field.editor()->read_only);

    int finishes = 0;
    field.editing_finished += [&] { ++finishes; };
    field.editor()->editing_finished();
    REQUIRE(finishes == 1);
}

TEST_CASE("text field lays out its editor inside theme padding")
{
    text_field field;
    field.width = 200;
    field.height = 40;

    REQUIRE(field.editor()->x == light_theme().horizontal_padding);
    REQUIRE(field.editor()->width ==
            200 - light_theme().horizontal_padding * 2);
    REQUIRE(field.editor()->height == 40);
    REQUIRE(field.implicit_height == light_theme().control_height);
}
