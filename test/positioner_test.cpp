#include <circle/column.hpp>
#include <circle/grid.hpp>
#include <circle/item.hpp>
#include <circle/list_model.hpp>
#include <circle/repeater.hpp>
#include <circle/row.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/transition.hpp>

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

class counting_row : public row
{
public:
    int repositions{0};

protected:
    void reposition() override
    {
        ++repositions;
        row::reposition();
    }
};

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
        r->ensure_polished();
        REQUIRE(a->x == 0);
        REQUIRE(b->x == 30); // 20 + 10
        REQUIRE(c->x == 70); // 30 + 30 + 10
    }

    SECTION("hiding a child closes the gap and showing it reopens it")
    {
        b->visible = false;
        r->ensure_polished();
        REQUIRE(a->x == 0);
        REQUIRE(c->x == 30); // a.right + spacing

        b->visible = true;
        r->ensure_polished();
        REQUIRE(b->x == 30);
        REQUIRE(c->x == 70);
    }

    SECTION("destroying a middle child repairs the chain")
    {
        b.reset();
        r->ensure_polished();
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

    r->ensure_polished();
    REQUIRE(a->x == 5); // left_padding, not spacing
}

TEST_CASE("row does not zero the width of an invisible child")
{
    auto r = make_ptr<row>();
    auto hidden = make_box(99, 5);
    hidden->visible = false;
    r->add(hidden);

    r->ensure_polished();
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
        c->ensure_polished();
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

        c2->ensure_polished();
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
    r->ensure_polished();
    REQUIRE(c->x == 30);

    auto b = make_box(30, 5);
    r->insert(b, 1);

    r->ensure_polished();
    REQUIRE(a->x == 0);
    REQUIRE(b->x == 30); // 20 + 10
    REQUIRE(c->x == 70); // 30 + 30 + 10
}

TEST_CASE("insert_after places a child behind its sibling")
{
    auto r = make_ptr<row>();
    r->spacing = 10;

    auto a = make_box(20, 5);
    auto c = make_box(40, 5);
    r->add(a);
    r->add(c);

    auto b = make_box(30, 5);
    r->insert_after(a, b);

    r->ensure_polished();
    REQUIRE(a->x == 0);
    REQUIRE(b->x == 30);
    REQUIRE(c->x == 70);
}

TEST_CASE("insert_after appends when the sibling is not a child")
{
    auto r = make_ptr<row>();
    r->spacing = 10;

    auto a = make_box(20, 5);
    r->add(a);

    auto stranger = make_box(1, 1);
    auto b = make_box(30, 5);
    r->insert_after(stranger, b);

    r->ensure_polished();
    REQUIRE(b->x == 30);
}

TEST_CASE("children_width ignores invisible children")
{
    auto r = make_ptr<row>();
    auto a = make_box(20, 5);
    auto hidden = make_box(500, 5);
    hidden->visible = false;
    r->add(a);
    r->add(hidden);

    r->ensure_polished();
    REQUIRE(r->children_width == 20);
}

TEST_CASE("positioner adopts its children's size")
{
    SECTION("row")
    {
        auto r = make_ptr<row>();
        r->spacing = 10;

        auto a = make_box(20, 5);
        auto b = make_box(30, 7);
        r->add(a);
        r->add(b);

        r->ensure_polished();
        REQUIRE(r->width == 60); // 20 + 10 + 30
        REQUIRE(r->height == 7);
    }

    SECTION("column")
    {
        auto c = make_ptr<column>();
        c->spacing = 10;

        auto a = make_box(5, 20);
        auto b = make_box(7, 30);
        c->add(a);
        c->add(b);

        c->ensure_polished();
        REQUIRE(c->width == 7);
        REQUIRE(c->height == 60); // 20 + 10 + 30
    }
}

TEST_CASE("positioners ignore child visual transforms")
{
    auto r = make_ptr<counting_row>();
    r->spacing = 10;

    auto a = make_box(20, 5);
    auto b = make_box(30, 7);
    r->add(a);
    r->add(b);

    r->polish_tree();
    REQUIRE(r->repositions == 1);

    a->scale = 3.0f;
    a->rotation = 90.0f;
    a->opacity = 0.25f;
    a->transform_origin = item::top_left;
    r->polish_tree();

    REQUIRE(r->repositions == 1);
    REQUIRE(b->x == 30);
    REQUIRE(r->width == 60);
    REQUIRE(r->height == 7);
}

TEST_CASE("repeater keeps model order among the target's other children")
{
    auto r = make_ptr<row>();
    r->spacing = 10;

    auto head = make_box(5, 5);
    r->add(head);

    auto rep = r->add<repeater<unit>>();
    rep->set_target(r->tracking_from(&*r));
    rep->set_delegate<item>([](item& it, property<int>&, property<unit>& data) {
        it.width = *data;
        it.height = 5;
    });

    trackable<vector_model<unit>> model{{20, 30}};
    rep->set_model(model);

    auto tail = make_box(7, 5);
    r->add(tail);

    r->ensure_polished();
    REQUIRE(rep->count == 2);
    REQUIRE(head->x == 0);
    REQUIRE(rep->item_at(0)->x == 15); // head.right + spacing
    REQUIRE(rep->item_at(1)->x == 45); // 15 + 20 + spacing
    REQUIRE(tail->x == 85);            // 45 + 30 + spacing

    SECTION("inserting in the middle of the model keeps visual order")
    {
        model->insert(1, unit{40});
        r->ensure_polished();
        REQUIRE(rep->count == 3);
        REQUIRE(rep->item_at(0)->x == 15);
        REQUIRE(rep->item_at(1)->x == 45); // the new 40-wide item
        REQUIRE(rep->item_at(2)->x == 95); // 45 + 40 + spacing
        REQUIRE(tail->x == 135);           // 95 + 30 + spacing
    }

    SECTION("removing from the model closes the gap")
    {
        model->remove(0);
        r->ensure_polished();
        REQUIRE(rep->count == 1);
        REQUIRE(rep->item_at(0)->x == 15);
        REQUIRE(tail->x == 55); // 15 + 30 + spacing
    }
}

TEST_CASE("nested positioners settle within a single polish pass")
{
    auto outer = make_ptr<column>();
    outer->spacing = 4;

    auto first = make_ptr<row>();
    first->spacing = 10;
    auto a = make_box(20, 5);
    auto b = make_box(30, 7);
    first->add(a);
    first->add(b);

    auto second = make_ptr<row>();
    auto c = make_box(15, 3);
    second->add(c);

    outer->add(first);
    outer->add(second);

    // polish_tree() runs children first, so outer sees the final size of both
    // rows instead of lagging one frame behind per nesting level.
    outer->polish_tree();

    REQUIRE(first->width == 60); // 20 + 10 + 30
    REQUIRE(first->height == 7);
    REQUIRE(second->width == 15);
    REQUIRE(outer->width == 60);
    REQUIRE(outer->height == 14); // 7 + 4 + 3
    REQUIRE(second->y == 11);     // 7 + 4
}

TEST_CASE("a positioner does not re-arm itself after moving its children")
{
    auto r = make_ptr<counting_row>();
    auto a = make_box(20, 5);
    auto b = make_box(30, 7);
    r->add(a);
    r->add(b);

    r->polish_tree();
    REQUIRE(r->repositions == 1);
    REQUIRE(r->width == 50);

    // Nothing changed from the outside, so the moves performed above must not
    // have scheduled another layout pass.
    r->polish_tree();
    REQUIRE(r->repositions == 1);

    // A real change still gets through.
    r->spacing = 10;
    r->polish_tree();
    REQUIRE(r->repositions == 2);
    REQUIRE(r->width == 60);
}

TEST_CASE("Right-to-left positioners mirror placement")
{
    auto line = make_ptr<row>();
    line->spacing = 5;
    line->left_padding = 2;
    line->right_padding = 3;
    auto first = line->add<item>();
    first->width = 10;
    first->height = 10;
    auto second = line->add<item>();
    second->width = 20;
    second->height = 10;
    line->layout_direction = positioner::right_to_left;
    line->polish_tree();
    REQUIRE(*line->implicit_width == 40);
    REQUIRE(*first->x == 27);
    REQUIRE(*second->x == 2);

    line->width = 100;
    line->polish_tree();
    REQUIRE(*first->x == 87);
    REQUIRE(*second->x == 62);

    line->layout_direction = positioner::left_to_right;
    line->polish_tree();
    REQUIRE(*first->x == 2);
    REQUIRE(*second->x == 17);
    REQUIRE(*first->width == 10);

    auto cells = make_ptr<grid>();
    cells->columns = 2;
    cells->layout_direction = positioner::right_to_left;
    for (int i = 0; i < 3; ++i)
    {
        auto cell = cells->add<item>();
        cell->width = 10 + i * 10;
        cell->height = 10;
    }
    cells->polish_tree();
    REQUIRE(*cells->implicit_width == 50);
    REQUIRE(*cells->children()[0]->x == 40);
    REQUIRE(*cells->children()[1]->x == 0);
    REQUIRE(*cells->children()[2]->x == 20);
}

TEST_CASE("Positioners animate populated, added and moved children")
{
    runtime host;
    scene view{400, 100};
    auto line = view.content_item()->add<row>();
    line->spacing = 10;
    auto fade_in = make_ptr<transition>();
    fade_in->animate(&item::opacity, 0, 1, 100);
    auto slide = make_ptr<transition>();
    slide->animate(&item::x, {}, {}, 100);
    line->populate_transition = fade_in;
    line->add_transition = fade_in;
    line->move_transition = slide;

    auto first = line->add<item>();
    first->width = 20;
    first->height = 10;
    line->polish_tree();
    REQUIRE(*first->opacity == 0);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(*first->opacity == 1);

    auto inserted = make_ptr<item>();
    inserted->width = 30;
    inserted->height = 10;
    line->insert(inserted, 0);
    line->polish_tree();
    REQUIRE(*inserted->opacity == 0);
    // The first child slides from 0 towards its new place at 40.
    REQUIRE(*first->x == Approx(0));
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*first->x == Approx(20));
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*first->x == Approx(40));
    REQUIRE(*inserted->opacity == 1);
}

TEST_CASE("Column keeps children's x and Row keeps their y, as in Qt Quick")
{
    auto col = make_ptr<column>();
    col->width = 300;
    auto shifted = col->add<item>();
    shifted->x = 80;
    shifted->width = shifted->height = 20;
    auto right = col->add<item>();
    right->width = right->height = 20;
    right->anchors.set_right(item::tracking_from(col.get()), anchors::right);
    col->ensure_polished();
    REQUIRE(*shifted->x == 80);
    REQUIRE(*right->x == 280);
    REQUIRE(*right->y == 20);

    col->left_padding = 7;
    col->ensure_polished();
    REQUIRE(*shifted->x == 87);
    shifted->x = 10;
    col->ensure_polished();
    REQUIRE(*shifted->x == 10);

    auto line = make_ptr<row>();
    line->height = 100;
    auto centered = line->add<item>();
    centered->width = centered->height = 20;
    centered->anchors.set_vertical_center(item::tracking_from(line.get()),
                                          anchors::vertical_center);
    auto lowered = line->add<item>();
    lowered->y = 30;
    lowered->width = lowered->height = 20;
    line->ensure_polished();
    REQUIRE(*centered->y == 40);
    REQUIRE(*lowered->y == 30);
    REQUIRE(*lowered->x == 20);
}

TEST_CASE("Row and Column skip zero-sized children like Qt Quick")
{
    auto col = make_ptr<column>();
    col->spacing = 10;
    auto first = col->add<item>();
    first->width = 40;
    first->height = 20;
    auto flat = col->add<item>();
    flat->width = 40;
    auto thin = col->add<item>();
    thin->height = 20;
    auto last = col->add<item>();
    last->width = 40;
    last->height = 20;
    col->ensure_polished();
    REQUIRE(*last->y == 30);
    REQUIRE(*col->implicit_height == 50);

    auto line = make_ptr<row>();
    line->spacing = 10;
    auto left = line->add<item>();
    left->width = left->height = 20;
    auto empty = line->add<item>();
    empty->height = 20;
    auto right = line->add<item>();
    right->width = right->height = 20;
    line->ensure_polished();
    REQUIRE(*right->x == 30);
}

TEST_CASE(
    "Positioners include trailing padding in their implicit size like Qt Quick")
{
    const auto pad = [](positioner& value) {
        value.top_padding = 5;
        value.bottom_padding = 7;
        value.left_padding = 2;
        value.right_padding = 3;
    };

    auto col = make_ptr<column>();
    pad(*col);
    auto cell = col->add<item>();
    cell->width = cell->height = 10;
    col->polish_tree();
    REQUIRE(*col->implicit_width == 15);
    REQUIRE(*col->implicit_height == 22);

    auto empty = make_ptr<column>();
    pad(*empty);
    empty->polish_tree();
    REQUIRE(*empty->implicit_width == 5);
    REQUIRE(*empty->implicit_height == 12);

    auto line = make_ptr<row>();
    pad(*line);
    line->spacing = 4;
    auto first = line->add<item>();
    first->width = first->height = 10;
    auto second = line->add<item>();
    second->width = 10;
    second->height = 12;
    line->polish_tree();
    REQUIRE(*line->implicit_width == 29);
    REQUIRE(*line->implicit_height == 24);

    auto cells = make_ptr<grid>();
    pad(*cells);
    cells->columns = 2;
    auto only = cells->add<item>();
    only->width = only->height = 10;
    cells->polish_tree();
    REQUIRE(*cells->implicit_width == 15);
    REQUIRE(*cells->implicit_height == 22);
}
