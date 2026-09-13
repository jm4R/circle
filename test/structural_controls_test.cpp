#include <circle/controls/group_box.hpp>
#include <circle/controls/separator.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("separator follows orientation and thickness")
{
    separator value;
    value.thickness = 3;
    REQUIRE(value.orientation == separator::horizontal);
    REQUIRE(value.implicit_height == 3.0f);
    REQUIRE_FALSE(value.is_mouse_target());

    value.orientation = separator::vertical;
    REQUIRE(value.implicit_width == 3.0f);
    REQUIRE(value.implicit_height == 1.0f);
}

TEST_CASE("group box exposes a laid out content item")
{
    group_box value;
    value.width = 300;
    value.height = 180;
    value.title = "Preferences";

    REQUIRE(value.content_item);
    REQUIRE(value.content_item->x > 0);
    REQUIRE(value.content_item->y > 0);
    REQUIRE(value.content_item->width < value.width);
    REQUIRE(value.content_item->height < value.height);
    REQUIRE_FALSE(value.is_mouse_target());

    auto child = make_ptr<item>();
    value.content_item->add(child);
    REQUIRE(child->parent == value.content_item.get());
}
