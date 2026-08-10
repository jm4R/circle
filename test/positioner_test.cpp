#include <circle/column.hpp>
#include <circle/item.hpp>
#include <circle/row.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

ptr<item> make_box(unit w, unit h)
{
    auto it = make_ptr<item>();
    it->width = w;
    it->height = h;
    return it;
}

} // namespace

TEST_CASE("row lays out visible children")
{
    auto r = make_ptr<row>();
    r->spacing = 10;

    auto a = make_box(20, 5);
    auto b = make_box(30, 5);
    auto c = make_box(40, 5);
    r->add(a);
    r->add(b);
    r->add(c);

    SECTION("children are chained left to right with spacing")
    {
        REQUIRE(a->x == 0);
        REQUIRE(b->x == 30); // 20 + 10
        REQUIRE(c->x == 70); // 30 + 30 + 10
    }

    SECTION("hiding a child closes the gap and showing it reopens it")
    {
        b->visible = false;
        REQUIRE(a->x == 0);
        REQUIRE(c->x == 30); // a.right + spacing

        b->visible = true;
        REQUIRE(b->x == 30);
        REQUIRE(c->x == 70);
    }

    SECTION("destroying a middle child repairs the chain")
    {
        b.reset();
        r->ensure_positioned();
        REQUIRE(a->x == 0);
        REQUIRE(c->x == 30); // a.right + spacing
    }
}

TEST_CASE("row ignores an invisible leading child")
{
    // This is the repeater case: an invisible controller child must not
    // consume a layout slot, otherwise the first real item gets 'spacing'
    // instead of 'left_padding'.
    auto r = make_ptr<row>();
    r->spacing = 10;
    r->left_padding = 5;

    auto hidden = make_box(99, 5);
    hidden->visible = false;
    auto a = make_box(20, 5);
    r->add(hidden);
    r->add(a);

    REQUIRE(a->x == 5); // left_padding, not spacing
}

TEST_CASE("row does not zero the width of an invisible child")
{
    auto r = make_ptr<row>();
    auto hidden = make_box(99, 5);
    hidden->visible = false;
    r->add(hidden);

    REQUIRE(hidden->width == 99);
}

TEST_CASE("column lays out visible children")
{
    auto c = make_ptr<column>();
    c->spacing = 10;

    auto a = make_box(5, 20);
    auto b = make_box(5, 30);
    c->add(a);
    c->add(b);

    SECTION("children are chained top to bottom with spacing")
    {
        REQUIRE(a->y == 0);
        REQUIRE(b->y == 30); // 20 + 10
    }

    SECTION("invisible leading child consumes no slot")
    {
        auto c2 = make_ptr<column>();
        c2->spacing = 10;
        c2->top_padding = 5;

        auto hidden = make_box(5, 99);
        hidden->visible = false;
        auto first = make_box(5, 20);
        c2->add(hidden);
        c2->add(first);

        REQUIRE(first->y == 5); // top_padding, not spacing
    }
}

TEST_CASE("insert places a child at the requested position")
{
    auto r = make_ptr<row>();
    r->spacing = 10;

    auto a = make_box(20, 5);
    auto c = make_box(40, 5);
    r->add(a);
    r->add(c);
    REQUIRE(c->x == 30);

    auto b = make_box(30, 5);
    r->insert(b, 1);

    REQUIRE(a->x == 0);
    REQUIRE(b->x == 30); // 20 + 10
    REQUIRE(c->x == 70); // 30 + 30 + 10
}

TEST_CASE("children_width ignores invisible children")
{
    auto r = make_ptr<row>();
    auto a = make_box(20, 5);
    auto hidden = make_box(500, 5);
    hidden->visible = false;
    r->add(a);
    r->add(hidden);

    REQUIRE(r->children_width == 20);
}
