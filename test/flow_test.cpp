#include <circle/flow.hpp>
#include <circle/item.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

ptr<item> make_flow_box(unit width, unit height)
{
    auto value = make_ptr<item>();
    value->width = width;
    value->height = height;
    return value;
}

} // namespace

TEST_CASE("flow lays out children without a constraint")
{
    auto value = make_ptr<flow>();
    value->spacing = 5;
    auto a = make_flow_box(10, 10);
    auto b = make_flow_box(20, 15);
    auto c = make_flow_box(5, 8);
    value->add(a);
    value->add(b);
    value->add(c);

    value->force_layout();

    REQUIRE(a->x == Approx(0));
    REQUIRE(b->x == Approx(15));
    REQUIRE(c->x == Approx(40));
    REQUIRE(a->y == Approx(0));
    REQUIRE(b->y == Approx(0));
    REQUIRE(c->y == Approx(0));
}

TEST_CASE("flow wraps left to right at an explicit width")
{
    auto value = make_ptr<flow>();
    value->width = 35;
    value->spacing = 5;
    value->left_padding = 2;
    value->right_padding = 3;
    value->top_padding = 4;
    auto a = make_flow_box(10, 10);
    auto b = make_flow_box(15, 20);
    auto c = make_flow_box(10, 7);
    value->add(a);
    value->add(b);
    value->add(c);

    value->force_layout();

    REQUIRE(a->x == Approx(2));
    REQUIRE(a->y == Approx(4));
    REQUIRE(b->x == Approx(17));
    REQUIRE(b->y == Approx(4));
    REQUIRE(c->x == Approx(2));
    REQUIRE(c->y == Approx(29));
}

TEST_CASE("flow supports top to bottom direction")
{
    auto value = make_ptr<flow>();
    value->flow = flow::top_to_bottom;
    value->height = 40;
    value->spacing = 5;
    value->left_padding = 2;
    value->top_padding = 2;
    value->bottom_padding = 3;
    auto a = make_flow_box(10, 10);
    auto b = make_flow_box(20, 20);
    auto c = make_flow_box(7, 10);
    value->add(a);
    value->add(b);
    value->add(c);

    value->force_layout();

    REQUIRE(a->x == Approx(2));
    REQUIRE(a->y == Approx(2));
    REQUIRE(b->x == Approx(2));
    REQUIRE(b->y == Approx(17));
    REQUIRE(c->x == Approx(27));
    REQUIRE(c->y == Approx(2));
}

TEST_CASE("flow skips invisible and zero-sized children")
{
    auto value = make_ptr<flow>();
    auto hidden = make_flow_box(100, 100);
    hidden->visible = false;
    auto zero = make_flow_box(0, 100);
    auto a = make_flow_box(10, 10);
    auto b = make_flow_box(20, 10);
    value->add(hidden);
    value->add(zero);
    value->add(a);
    value->add(b);

    value->force_layout();

    REQUIRE(a->x == Approx(0));
    REQUIRE(a->y == Approx(0));
    REQUIRE(b->x == Approx(10));
    REQUIRE(b->y == Approx(0));
}

TEST_CASE("flow wraps after locking an implicit dimension at its current size")
{
    auto value = make_ptr<flow>();
    value->spacing = 5;
    auto first = make_flow_box(10, 20);
    value->add(first);
    auto extra = make_flow_box(10, 20);
    extra->visible = false;
    value->add(extra);

    SECTION("explicit width wraps the next child onto a new row")
    {
        value->force_layout();
        REQUIRE(value->width == Approx(10));
        value->width = *value->width;
        extra->visible = true;
        value->force_layout();

        REQUIRE(value->width == Approx(10));
        REQUIRE(value->implicit_height == Approx(45));
        REQUIRE(extra->x == Approx(0));
        REQUIRE(extra->y == Approx(25));
    }

    SECTION("explicit height wraps the next child into a new column")
    {
        value->flow = flow::top_to_bottom;
        value->force_layout();
        REQUIRE(value->height == Approx(20));
        value->height = *value->height;
        extra->visible = true;
        value->force_layout();

        REQUIRE(value->height == Approx(20));
        REQUIRE(value->implicit_width == Approx(25));
        REQUIRE(extra->x == Approx(15));
        REQUIRE(extra->y == Approx(0));
    }
}

TEST_CASE("flow responds to geometry changes on the next polish")
{
    auto value = make_ptr<flow>();
    value->width = 30;
    auto a = make_flow_box(10, 10);
    auto b = make_flow_box(10, 10);
    value->add(a);
    value->add(b);
    value->force_layout();
    REQUIRE(b->x == Approx(10));
    REQUIRE(b->y == Approx(0));

    a->width = 25;
    value->force_layout();
    REQUIRE(b->x == Approx(0));
    REQUIRE(b->y == Approx(10));
}
