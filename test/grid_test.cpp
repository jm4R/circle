#include <circle/grid.hpp>
#include <circle/item.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

ptr<item> make_grid_box(unit width, unit height)
{
    auto value = make_ptr<item>();
    value->width = width;
    value->height = height;
    return value;
}

} // namespace

TEST_CASE("grid defaults to four columns")
{
    auto value = make_ptr<grid>();
    auto a = make_grid_box(50, 50);
    auto b = make_grid_box(20, 50);
    auto c = make_grid_box(50, 20);
    auto d = make_grid_box(50, 50);
    auto e = make_grid_box(10, 10);
    value->add(a);
    value->add(b);
    value->add(c);
    value->add(d);
    value->add(e);

    value->force_layout();

    REQUIRE(value->rows == -1);
    REQUIRE(value->columns == -1);
    REQUIRE(a->x == Approx(0));
    REQUIRE(b->x == Approx(50));
    REQUIRE(c->x == Approx(70));
    REQUIRE(d->x == Approx(120));
    REQUIRE(e->x == Approx(0));
    REQUIRE(e->y == Approx(50));
}

TEST_CASE("grid spacing and padding reposition children reactively")
{
    auto value = make_ptr<grid>();
    value->columns = 2;
    value->spacing = 5;
    value->left_padding = 3;
    value->top_padding = 4;
    auto a = make_grid_box(10, 20);
    auto b = make_grid_box(30, 10);
    auto c = make_grid_box(8, 6);
    value->add(a);
    value->add(b);
    value->add(c);
    int completions = 0;
    value->positioning_complete += [&] { ++completions; };

    value->force_layout();
    REQUIRE(a->x == Approx(3));
    REQUIRE(a->y == Approx(4));
    REQUIRE(b->x == Approx(18));
    REQUIRE(c->x == Approx(3));
    REQUIRE(c->y == Approx(29));
    REQUIRE(completions == 1);

    value->spacing = 9;
    value->force_layout();
    REQUIRE(b->x == Approx(22));
    REQUIRE(c->y == Approx(33));

    value->column_spacing = 2;
    value->spacing = 7;
    value->force_layout();
    REQUIRE(b->x == Approx(15));
    REQUIRE(c->y == Approx(31));
}

TEST_CASE("grid supports top to bottom flow")
{
    auto value = make_ptr<grid>();
    value->rows = 2;
    value->flow = grid::top_to_bottom;
    auto a = make_grid_box(10, 20);
    auto b = make_grid_box(30, 10);
    auto c = make_grid_box(5, 15);
    value->add(a);
    value->add(b);
    value->add(c);

    value->force_layout();

    REQUIRE(a->x == Approx(0));
    REQUIRE(a->y == Approx(0));
    REQUIRE(b->x == Approx(0));
    REQUIRE(b->y == Approx(20));
    REQUIRE(c->x == Approx(30));
    REQUIRE(c->y == Approx(0));
}

TEST_CASE("grid skips invisible and zero-sized children")
{
    auto value = make_ptr<grid>();
    value->columns = 2;
    auto hidden = make_grid_box(100, 100);
    hidden->visible = false;
    auto zero = make_grid_box(0, 100);
    auto a = make_grid_box(10, 10);
    auto b = make_grid_box(20, 10);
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

TEST_CASE("grid responds to child geometry changes on the next polish")
{
    auto value = make_ptr<grid>();
    value->columns = 2;
    auto a = make_grid_box(10, 10);
    auto b = make_grid_box(10, 10);
    value->add(a);
    value->add(b);
    value->force_layout();
    REQUIRE(b->x == Approx(10));

    a->width = 30;
    REQUIRE(b->x == Approx(10));
    value->force_layout();
    REQUIRE(b->x == Approx(30));
}
