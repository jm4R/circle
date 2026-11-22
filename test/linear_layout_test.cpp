#include <circle/column_layout.hpp>
#include <circle/row_layout.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("row_layout negotiates preferred sizes")
{
    auto layout = make_ptr<row_layout>();
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = 20;
    first->implicit_height = 10;
    second->implicit_width = 30;
    second->implicit_height = 20;

    layout->ensure_polished();

    REQUIRE(layout->implicit_width == Approx(55));
    REQUIRE(layout->implicit_height == Approx(20));
    REQUIRE(first->x == Approx(0));
    REQUIRE(second->x == Approx(25));
    REQUIRE(first->y == Approx(5));
    REQUIRE(second->y == Approx(0));
    REQUIRE(first->width == Approx(20));
    REQUIRE(second->width == Approx(30));
}

TEST_CASE("row_layout distributes space between fill children")
{
    auto layout = make_ptr<row_layout>();
    layout->width = 100;
    layout->height = 30;
    layout->spacing = 0;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = 20;
    second->implicit_width = 20;
    first->implicit_height = 10;
    second->implicit_height = 10;
    first->layout().fill_width = true;
    second->layout().fill_width = true;
    first->layout().horizontal_stretch_factor = 1;
    second->layout().horizontal_stretch_factor = 3;
    first->layout().maximum_width = 30;

    layout->ensure_polished();

    REQUIRE(first->width == Approx(30));
    REQUIRE(second->width == Approx(70));
    REQUIRE(second->x == Approx(30));
}

TEST_CASE("row_layout applies margins and cross-axis hints")
{
    auto layout = make_ptr<row_layout>();
    layout->width = 80;
    layout->height = 40;
    auto child = layout->add<item>();
    child->implicit_width = 20;
    child->implicit_height = 10;
    child->layout().fill_height = true;
    child->layout().top_margin = 3;
    child->layout().bottom_margin = 7;
    child->layout().left_margin = 4;

    layout->ensure_polished();

    REQUIRE(child->x == Approx(4));
    REQUIRE(child->y == Approx(3));
    REQUIRE(child->width == Approx(20));
    REQUIRE(child->height == Approx(30));
}

TEST_CASE("column_layout uses left alignment and negotiates height")
{
    auto layout = make_ptr<column_layout>();
    layout->width = 60;
    layout->height = 100;
    layout->spacing = 10;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = 20;
    second->implicit_width = 30;
    first->implicit_height = 20;
    second->implicit_height = 30;
    first->layout().fill_height = true;
    second->layout().fill_height = true;
    second->layout().fill_width = true;

    layout->ensure_polished();

    REQUIRE(first->x == Approx(0));
    REQUIRE(second->x == Approx(0));
    REQUIRE(first->width == Approx(20));
    REQUIRE(second->width == Approx(60));
    REQUIRE(first->height == Approx(36));
    REQUIRE(second->height == Approx(54));
    REQUIRE(second->y == Approx(46));
}

TEST_CASE("linear layouts react to attached hint changes")
{
    auto layout = make_ptr<row_layout>();
    auto child = layout->add<item>();
    child->implicit_width = 10;
    child->implicit_height = 10;
    layout->ensure_polished();

    child->layout().preferred_width = 42;
    layout->ensure_polished();

    REQUIRE(layout->implicit_width == Approx(42));
    REQUIRE(child->width == Approx(42));
}

TEST_CASE("row_layout supports right-to-left placement")
{
    auto layout = make_ptr<row_layout>();
    layout->width = 100;
    layout->spacing = 5;
    layout->layout_direction = linear_layout::right_to_left;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = 20;
    second->implicit_width = 30;

    layout->ensure_polished();

    REQUIRE(first->x == Approx(80));
    REQUIRE(second->x == Approx(45));
}

TEST_CASE("linear layouts honor minimum sizes while shrinking")
{
    auto layout = make_ptr<row_layout>();
    layout->width = 25;
    layout->spacing = 0;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = 20;
    second->implicit_width = 20;
    first->layout().fill_width = true;
    second->layout().fill_width = true;
    first->layout().minimum_width = 15;

    layout->ensure_polished();

    REQUIRE(first->width == Approx(15));
    REQUIRE(second->width == Approx(10));
}

TEST_CASE("linear layouts apply explicit cross-axis alignment")
{
    auto row = make_ptr<row_layout>();
    row->height = 40;
    auto bottom = row->add<item>();
    bottom->implicit_height = 10;
    bottom->layout().alignment = align_bottom;
    row->ensure_polished();

    auto column = make_ptr<column_layout>();
    column->width = 50;
    auto centered = column->add<item>();
    centered->implicit_width = 10;
    centered->layout().alignment = align_hcenter;
    column->ensure_polished();

    REQUIRE(bottom->y == Approx(30));
    REQUIRE(centered->x == Approx(20));
}

TEST_CASE("linear layouts support uniform cells")
{
    auto layout = make_ptr<row_layout>();
    layout->width = 100;
    layout->uniform_cell_sizes = true;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = 10;
    second->implicit_width = 30;

    layout->ensure_polished();

    REQUIRE(first->width == Approx(47.5));
    REQUIRE(second->width == Approx(47.5));
    REQUIRE(second->x == Approx(52.5));
}

TEST_CASE("linear layouts ignore invisible children")
{
    auto layout = make_ptr<column_layout>();
    auto visible = layout->add<item>();
    auto hidden = layout->add<item>();
    visible->implicit_height = 12;
    visible->implicit_width = 9;
    hidden->implicit_height = 100;
    hidden->implicit_width = 100;
    hidden->visible = false;

    layout->ensure_polished();

    REQUIRE(layout->implicit_width == Approx(9));
    REQUIRE(layout->implicit_height == Approx(12));
}

TEST_CASE("nested layouts only grow when a child fills that direction")
{
    auto column = make_ptr<column_layout>();
    column->width = 200;
    column->height = 300;
    column->spacing = 0;
    auto header = column->add<row_layout>();
    auto header_label = header->add<item>();
    header_label->implicit_width = 50;
    header_label->implicit_height = 40;
    auto body = column->add<row_layout>();
    auto card = body->add<item>();
    card->layout().fill_width = true;
    card->layout().fill_height = true;

    header->ensure_polished();
    body->ensure_polished();
    column->ensure_polished();

    REQUIRE(header->layout().effective_maximum_height() == Approx(40));
    REQUIRE(header->layout().effective_maximum_width() == Approx(50));
    REQUIRE(body->layout().effective_maximum_height() < 0);
    REQUIRE(header->height == Approx(40));
    REQUIRE(header->width == Approx(50));
    REQUIRE(body->y == Approx(40));
    REQUIRE(body->height == Approx(260));
    REQUIRE(body->width == Approx(200));
}

TEST_CASE("linear layouts follow children re-measured while arranging")
{
    runtime host;
    scene view{300, 400};
    auto column = view.content_item->add<column_layout>();
    column->width = 300;
    column->height = 400;
    auto note = column->add<text>();
    note->text = "A wrapped note that needs several lines at small widths.";
    note->wrap_mode = text::word_wrap;
    note->layout().fill_width = true;
    auto below = column->add<item>();
    below->implicit_height = 20;

    column->polish_tree();
    REQUIRE(*note->height == Approx(*note->implicit_height));
    REQUIRE(*below->y > *note->height);
    const unit wide_height = *note->height;

    column->width = 40;
    column->polish_tree();
    REQUIRE(*note->height == Approx(*note->implicit_height));
    REQUIRE(*note->height > wide_height);

    column->width = 300;
    column->polish_tree();
    REQUIRE(*note->height == Approx(wide_height));
}
