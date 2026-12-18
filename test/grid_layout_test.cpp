#include <catch2/catch.hpp>
#include <circle/column_layout.hpp>
#include <circle/grid_layout.hpp>

using namespace circle;

TEST_CASE("GridLayout disconnects observations when a child leaves")
{
    auto child = make_ptr<item>();
    child->implicit_width = 20;
    child->implicit_height = 10;
    auto other = make_ptr<grid_layout>();
    {
        auto grid = make_ptr<grid_layout>();
        for (int iteration = 0; iteration < 10; ++iteration)
        {
            grid->add(child);
            grid->polish_tree();
            other->add(child);
            grid->polish_tree();
            child->layout().preferred_width = 30 + iteration;
            other->polish_tree();
            REQUIRE(*child->width == Approx(30 + iteration));
        }
    }
    child->implicit_width = 80;
    child->layout().preferred_width = 90;
    other->polish_tree();
    REQUIRE(*child->width == Approx(90));
}

TEST_CASE("GridLayout automatically accommodates a spanning child")
{
    trackable<grid_layout> grid;
    auto child = grid->add<item>();
    child->implicit_width = 40;
    child->implicit_height = 20;
    child->layout().column_span = 3;
    grid->polish_tree();
    REQUIRE(*grid->implicit_width == Approx(40));
    REQUIRE(*grid->implicit_height == Approx(20));
    REQUIRE(*child->width == Approx(40));
}

TEST_CASE("GridLayout sizes fills spans and skips invisible children")
{
    trackable<grid_layout> grid;
    grid->columns = 2;
    grid->width = 205;
    grid->height = 65;
    auto first = grid->add<item>();
    auto second = grid->add<item>();
    auto span = grid->add<item>();
    for (auto child : {first, second, span})
    {
        child->implicit_width = 40;
        child->implicit_height = 30;
        child->layout().fill_width = true;
        child->layout().fill_height = true;
    }
    span->layout().column_span = 2;
    first->anchors.fill(grid);
    grid->polish_tree();
    REQUIRE(*first->width == Approx(100));
    REQUIRE(*second->x == Approx(105));
    REQUIRE(*span->y == Approx(35));
    REQUIRE(*span->width == Approx(205));
    second->visible = false;
    grid->polish_tree();
    REQUIRE(*span->y == Approx(35));
    grid->layout_direction = linear_layout::right_to_left;
    grid->polish_tree();
    REQUIRE(*first->x == Approx(*grid->width - *first->width));
}

TEST_CASE("GridLayout reacts to attached size hints and explicit cells")
{
    trackable<grid_layout> grid;
    grid->columns = 2;
    auto child = grid->add<item>();
    child->layout().row = 1;
    child->layout().column = 1;
    child->implicit_width = 20;
    child->implicit_height = 10;
    grid->polish_tree();
    REQUIRE(*grid->implicit_width == Approx(20));
    REQUIRE(*grid->implicit_height == Approx(10));
    child->layout().preferred_width = 50;
    child->layout().margins = 3;
    grid->polish_tree();
    REQUIRE(*grid->implicit_width == Approx(56));
    REQUIRE(*child->width == Approx(50));
}

TEST_CASE("GridLayout derives its maximum from non-filling tracks")
{
    auto column = make_ptr<column_layout>();
    column->width = 200;
    column->height = 300;
    column->spacing = 0;
    auto grid = column->add<grid_layout>();
    grid->columns = 2;
    grid->column_spacing = 4;
    grid->row_spacing = 4;
    for (int i = 0; i < 4; ++i)
    {
        auto cell = grid->add<item>();
        cell->implicit_width = 30;
        cell->implicit_height = 20;
    }
    auto filler = column->add<item>();
    filler->layout().fill_width = true;
    filler->layout().fill_height = true;

    grid->ensure_polished();
    column->ensure_polished();

    REQUIRE(grid->layout().effective_maximum_width() == Approx(64));
    REQUIRE(grid->layout().effective_maximum_height() == Approx(44));
    REQUIRE(grid->height == Approx(44));
    REQUIRE(filler->y == Approx(44));
    REQUIRE(filler->height == Approx(256));
}

TEST_CASE("GridLayout snaps tracks and centred children to whole pixels")
{
    auto layout = make_ptr<grid_layout>();
    layout->width = 101;
    layout->height = 51;
    layout->columns = 2;
    layout->column_spacing = 0;
    layout->row_spacing = 0;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    auto third = layout->add<item>();
    first->implicit_width = third->implicit_width = 10;
    second->implicit_width = 20;
    first->implicit_height = second->implicit_height = third->implicit_height =
        10;
    second->layout().fill_width = true;

    layout->ensure_polished();

    // Measured with Qt Quick Layouts 6.10.
    REQUIRE(first->y == Approx(8));
    REQUIRE(second->x == Approx(10));
    REQUIRE(second->width == Approx(91));
    REQUIRE(third->y == Approx(34));
}

TEST_CASE("GridLayout rounds implicit sizes and cell minimums up")
{
    // Measured with Qt Quick Layouts 6.10.
    auto layout = make_ptr<grid_layout>();
    layout->columns = 2;
    layout->column_spacing = 0;
    layout->row_spacing = 0;
    auto implicit = layout->add<item>();
    implicit->implicit_width = 10.3f;
    implicit->implicit_height = 4.4f;
    auto explicit_preferred = layout->add<item>();
    explicit_preferred->implicit_height = 4;
    explicit_preferred->layout().preferred_width = 7.6f;

    layout->ensure_polished();

    REQUIRE(layout->implicit_width == Approx(19));
    REQUIRE(layout->implicit_height == Approx(5));
    REQUIRE(implicit->width == Approx(11));
    REQUIRE(implicit->height == Approx(5));
    REQUIRE(explicit_preferred->x == Approx(11));
    REQUIRE(explicit_preferred->width == Approx(7.6));
}

TEST_CASE("GridLayout places automatic cells after the previous cell")
{
    // Measured with Qt Quick Layouts 6.10: automatic placement continues from
    // the previous child's cell and never fills a hole left behind; an
    // explicit row or column moves that position, and an unset component of
    // an explicit cell is 0.
    auto layout = make_ptr<grid_layout>();
    layout->columns = 3;
    layout->column_spacing = 0;
    layout->row_spacing = 0;
    const auto add_box = [&] {
        auto box = layout->add<item>();
        box->implicit_width = 20;
        box->implicit_height = 20;
        return box;
    };

    SECTION("a span that does not fit leaves a hole behind")
    {
        auto first = add_box();
        auto second = add_box();
        auto wide = add_box();
        wide->implicit_width = 40;
        wide->layout().column_span = 2;
        auto last = add_box();
        layout->ensure_polished();
        REQUIRE(first->x == Approx(0));
        REQUIRE(second->x == Approx(20));
        REQUIRE(wide->x == Approx(0));
        REQUIRE(wide->y == Approx(20));
        REQUIRE(last->x == Approx(40));
        REQUIRE(last->y == Approx(20));
    }
    SECTION("an explicit cell moves the automatic position")
    {
        auto pinned = add_box();
        pinned->layout().row = 1;
        pinned->layout().column = 1;
        auto next = add_box();
        auto wrapped = add_box();
        layout->ensure_polished();
        // Row 0 stays empty and collapses.
        REQUIRE(pinned->x == Approx(20));
        REQUIRE(pinned->y == Approx(0));
        REQUIRE(next->x == Approx(40));
        REQUIRE(next->y == Approx(0));
        REQUIRE(wrapped->x == Approx(0));
        REQUIRE(wrapped->y == Approx(20));
    }
    SECTION("a row without a column starts at column 0")
    {
        auto first = add_box();
        auto row_only = add_box();
        row_only->layout().row = 1;
        auto next = add_box();
        layout->ensure_polished();
        REQUIRE(first->x == Approx(0));
        REQUIRE(first->y == Approx(0));
        REQUIRE(row_only->x == Approx(0));
        REQUIRE(row_only->y == Approx(20));
        REQUIRE(next->x == Approx(20));
        REQUIRE(next->y == Approx(20));
    }
}

TEST_CASE("GridLayout with a negative size keeps its children in place")
{
    trackable<grid_layout> grid;
    grid->columns = 2;
    grid->width = 100;
    grid->height = 40;
    auto first = grid->add<item>();
    auto second = grid->add<item>();
    for (auto* child : {first.get(), second.get()})
    {
        child->implicit_width = 20;
        child->implicit_height = 10;
        child->layout().fill_width = true;
    }
    grid->polish_tree();
    REQUIRE(*first->width == Approx(47.5).margin(1));
    const unit second_x = *second->x;

    grid->width = -10;
    second->implicit_width = 30;
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(55));
    CHECK(*first->width == Approx(47.5).margin(1));
    CHECK(*second->x == Approx(second_x));
}
