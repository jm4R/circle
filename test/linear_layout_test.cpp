#include <algorithm>
#include <circle/column_layout.hpp>
#include <circle/grid_layout.hpp>
#include <circle/row_layout.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <cmath>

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

    REQUIRE(first->width == Approx(28).margin(1.05));
    REQUIRE(second->width == Approx(72).margin(1.05));
    REQUIRE(second->x == Approx(28).margin(1.05));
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
    REQUIRE(second->x == Approx(27));
}

TEST_CASE("column_layout mirrors explicit horizontal alignment right to left")
{
    auto layout = make_ptr<column_layout>();
    layout->width = 100;
    layout->layout_direction = linear_layout::right_to_left;
    auto add_child = [&](std::uint32_t alignment, bool fill) {
        auto child = layout->add<item>();
        child->implicit_width = 20;
        child->implicit_height = 10;
        child->layout().left_margin = 10;
        child->layout().alignment = alignment;
        child->layout().fill_width = fill;
        return child;
    };
    auto left = add_child(align_left, false);
    auto right = add_child(align_right, false);
    auto centred = add_child(align_hcenter, false);
    auto plain = add_child(align_none, false);
    auto filled = add_child(align_none, true);

    layout->ensure_polished();

    // Measured with Qt Quick Layouts 6.10.
    REQUIRE(left->x == Approx(80));
    REQUIRE(right->x == Approx(10));
    REQUIRE(centred->x == Approx(45));
    REQUIRE(plain->x == Approx(80));
    REQUIRE(filled->x == Approx(10));
    REQUIRE(filled->width == Approx(90));
}

TEST_CASE("column_layout narrower than its minimum overflows to the left "
          "right to left")
{
    auto layout = make_ptr<column_layout>();
    layout->width = 100;
    layout->spacing = 0;
    layout->layout_direction = linear_layout::right_to_left;
    auto add_child = [&] {
        auto child = layout->add<item>();
        child->implicit_width = 40;
        child->implicit_height = 10;
        return child;
    };
    auto wide = add_child();
    wide->layout().fill_width = true;
    wide->layout().minimum_width = 150;
    auto plain = add_child();
    auto right = add_child();
    right->layout().alignment = align_right;
    auto margins = add_child();
    margins->layout().left_margin = 5;
    margins->layout().right_margin = 20;

    layout->ensure_polished();

    // Measured with Qt Quick Layouts 6.10: the cells take the minimum width
    // and mirror around the layout's own width.
    REQUIRE(wide->x == Approx(-50));
    REQUIRE(wide->width == Approx(150));
    REQUIRE(plain->x == Approx(60));
    REQUIRE(right->x == Approx(-50));
    REQUIRE(margins->x == Approx(40));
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

    REQUIRE(first->width == Approx(18).margin(1.05));
    REQUIRE(second->width == Approx(7).margin(1.05));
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

TEST_CASE("linear layouts narrower than their minimum use the minimum "
          "cross size for every child")
{
    auto column = make_ptr<column_layout>();
    column->width = 100;
    auto filling = column->add<item>();
    filling->implicit_height = 10;
    filling->layout().fill_width = true;
    auto wide = column->add<item>();
    wide->implicit_height = 10;
    wide->layout().preferred_width = 200;
    auto centered = column->add<item>();
    centered->implicit_width = 50;
    centered->implicit_height = 10;
    centered->layout().alignment = align_hcenter;
    auto right = column->add<item>();
    right->implicit_width = 50;
    right->implicit_height = 10;
    right->layout().alignment = align_right;
    column->ensure_polished();

    REQUIRE(filling->width == Approx(200));
    REQUIRE(wide->width == Approx(200));
    REQUIRE(centered->x == Approx(75));
    REQUIRE(right->x == Approx(150));

    auto row = make_ptr<row_layout>();
    row->height = 20;
    auto stretched = row->add<item>();
    stretched->implicit_width = 10;
    stretched->layout().fill_height = true;
    auto tall = row->add<item>();
    tall->implicit_width = 10;
    tall->layout().minimum_height = 60;
    tall->layout().fill_height = true;
    auto small = row->add<item>();
    small->implicit_width = 10;
    small->implicit_height = 10;
    row->ensure_polished();

    REQUIRE(stretched->height == Approx(60));
    REQUIRE(tall->height == Approx(60));
    REQUIRE(small->y == Approx(25));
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
    first->layout().fill_width = true;
    second->layout().fill_width = true;

    layout->ensure_polished();

    REQUIRE(first->width == Approx(48));
    REQUIRE(second->width == Approx(47));
    REQUIRE(second->x == Approx(53));
}

TEST_CASE("linear layouts snap cells and centred children to whole pixels")
{
    auto layout = make_ptr<row_layout>();
    layout->width = 100.4f;
    layout->height = 31;
    layout->spacing = 0;
    layout->layout_direction = row_layout::right_to_left;
    std::vector<item_ptr> children;
    for (int index = 0; index < 3; ++index)
    {
        auto child = layout->add<item>();
        child->implicit_width = 10;
        child->implicit_height = 10;
        child->layout().fill_width = true;
        children.push_back(child);
    }

    layout->ensure_polished();

    // Measured with Qt Quick Layouts 6.10.
    REQUIRE(children[0]->x == Approx(67.4));
    REQUIRE(children[0]->width == Approx(33));
    REQUIRE(children[0]->y == Approx(11));
    REQUIRE(children[1]->x == Approx(33.4));
    REQUIRE(children[1]->width == Approx(34));
    REQUIRE(children[2]->x == Approx(0.4).margin(0.001));
    REQUIRE(children[2]->width == Approx(33));
}

TEST_CASE("column_layout spreads surplus height in whole pixels")
{
    auto layout = make_ptr<column_layout>();
    layout->width = 50;
    layout->height = 61;
    layout->spacing = 6;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    first->implicit_width = second->implicit_width = 10;
    first->implicit_height = 10;
    second->implicit_height = 20;

    layout->ensure_polished();

    // Measured with Qt Quick Layouts 6.10: the second cell starts at 24.33,
    // snapped to 24, and its centred child at 32.5, snapped to 33.
    REQUIRE(first->y == Approx(4));
    REQUIRE(second->y == Approx(33));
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
    auto column = view.content_item()->add<column_layout>();
    column->width = 300;
    column->height = 400;
    auto note = column->add<text>();
    note->text = "A wrapped note that needs several lines at small widths.";
    note->wrap_mode = text::word_wrap;
    note->layout().fill_width = true;
    auto below = column->add<item>();
    below->implicit_height = 20;

    column->polish_tree();
    REQUIRE(*note->height == Approx(std::ceil(*note->implicit_height)));
    REQUIRE(*below->y > *note->height);
    const unit wide_height = *note->height;

    column->width = 40;
    column->polish_tree();
    REQUIRE(*note->height == Approx(std::ceil(*note->implicit_height)));
    REQUIRE(*note->height > wide_height);

    column->width = 300;
    column->polish_tree();
    REQUIRE(*note->height == Approx(wide_height));
}

TEST_CASE("Nested linear layouts propagate minimum widths through both axes",
          "[nested-layout-minimum]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 640;
    outer->height = 200;
    outer->spacing = 20;
    auto group = outer->add<column_layout>();
    group->layout().preferred_width = 360;
    auto cards = group->add<row_layout>();
    cards->spacing = 12;
    auto first = cards->add<item>();
    first->layout().minimum_width = 160;
    first->layout().preferred_width = 200;
    first->layout().fill_width = true;
    first->layout().right_margin = 4;
    auto second = cards->add<item>();
    second->layout().minimum_width = 140;
    second->layout().preferred_width = 180;
    second->layout().fill_width = true;
    auto sibling = outer->add<item>();
    sibling->layout().minimum_width = 180;
    sibling->layout().preferred_width = 600;
    sibling->layout().fill_width = true;
    unit minimum = 316;
    SECTION("Default filling cards") {}
    SECTION("Hidden card")
    {
        second->visible = false;
        minimum = 164;
    }
    SECTION("Margins and a side override")
    {
        first->layout().margins = 10;
        second->layout().margins = 10;
        minimum = 346;
    }
    SECTION("Non-filling card keeps its preferred width")
    {
        first->layout().fill_width = false;
        minimum = 356;
    }
    SECTION("Minimum changes after the first layout pass")
    {
        outer->polish_tree();
        second->layout().minimum_width = 200;
        minimum = 376;
    }
    SECTION("Visibility changes after the first layout pass")
    {
        second->visible = false;
        outer->polish_tree();
        second->visible = true;
    }
    outer->polish_tree();
    // The explicit preferred width caps the derived minimum (Qt Quick).
    REQUIRE(*group->width >= std::min<unit>(minimum, 360) - .01f);
    REQUIRE(*cards->width >= minimum - .01f);
    if (second->visible)
    {
        REQUIRE(*second->x + *second->width <= *cards->width + .01f);
    }
    REQUIRE(*sibling->x >= *group->x + *group->width + 20 - .01f);
    REQUIRE(*sibling->x + *sibling->width <= *outer->width + .01f);
}

TEST_CASE("Nested linear layouts propagate minimum heights",
          "[nested-layout-minimum]")
{
    auto outer = make_ptr<column_layout>();
    outer->width = 240;
    outer->height = 360;
    outer->spacing = 12;
    auto group = outer->add<column_layout>();
    group->layout().preferred_height = 160;
    group->spacing = 8;
    auto first = group->add<item>();
    first->layout().minimum_height = 120;
    first->layout().preferred_height = 150;
    first->layout().fill_height = true;
    auto second = group->add<item>();
    second->layout().minimum_height = 100;
    second->layout().preferred_height = 130;
    second->layout().fill_height = true;
    auto sibling = outer->add<item>();
    sibling->layout().minimum_height = 60;
    sibling->layout().preferred_height = 400;
    sibling->layout().fill_height = true;
    outer->polish_tree();
    // The explicit preferred height caps the derived minimum, so the group
    // keeps 160 and its children overflow it at their minima (Qt Quick).
    REQUIRE(group->height == Approx(160));
    REQUIRE(second->y == Approx(128));
    REQUIRE(second->height == Approx(100));
    REQUIRE(sibling->y == Approx(172));
    REQUIRE(sibling->height == Approx(188));
}

TEST_CASE("GridLayout contributes its minimum to a linear parent",
          "[nested-layout-minimum]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 500;
    outer->height = 200;
    outer->spacing = 20;
    auto grid = outer->add<grid_layout>();
    grid->columns = 2;
    grid->column_spacing = 10;
    grid->layout().preferred_width = 200;
    auto first = grid->add<item>();
    first->layout().minimum_width = 100;
    first->layout().preferred_width = 150;
    first->layout().fill_width = true;
    auto second = grid->add<item>();
    second->layout().minimum_width = 140;
    second->layout().preferred_width = 180;
    second->layout().fill_width = true;
    auto sibling = outer->add<item>();
    sibling->layout().minimum_width = 80;
    sibling->layout().preferred_width = 600;
    sibling->layout().fill_width = true;
    outer->polish_tree();
    // The explicit preferred width caps the derived minimum of 250 (Qt Quick).
    REQUIRE(grid->width == Approx(200));
    REQUIRE(first->width == Approx(100));
    REQUIRE(second->x == Approx(110));
    REQUIRE(second->width == Approx(140));
    REQUIRE(sibling->x == Approx(220));
    REQUIRE(sibling->width == Approx(280));
}

TEST_CASE("GridLayout respects a nested linear layouts minimum",
          "[nested-layout-minimum]")
{
    auto grid = make_ptr<grid_layout>();
    grid->columns = 2;
    grid->column_spacing = 20;
    grid->width = 500;
    grid->height = 200;
    auto group = grid->add<row_layout>();
    group->spacing = 8;
    group->layout().preferred_width = 200;
    auto first = group->add<item>();
    first->layout().minimum_width = 110;
    first->layout().preferred_width = 150;
    first->layout().fill_width = true;
    auto second = group->add<item>();
    second->layout().minimum_width = 130;
    second->layout().preferred_width = 180;
    second->layout().fill_width = true;
    auto sibling = grid->add<item>();
    sibling->layout().minimum_width = 80;
    sibling->layout().preferred_width = 600;
    sibling->layout().fill_width = true;
    grid->polish_tree();
    // The explicit preferred width caps the derived minimum of 248 (Qt Quick).
    REQUIRE(group->width == Approx(200));
    REQUIRE(first->width == Approx(110));
    REQUIRE(second->x == Approx(118));
    REQUIRE(second->width == Approx(130));
    REQUIRE(sibling->x == Approx(220));
    REQUIRE(sibling->width == Approx(280));
}

TEST_CASE("GridLayout minimum includes non-filling items in a filled track",
          "[nested-layout-minimum]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 140;
    outer->spacing = 0;
    auto grid = outer->add<grid_layout>();
    grid->columns = 1;
    grid->layout().preferred_width = 80;
    auto fixed = grid->add<item>();
    fixed->implicit_width = 80;
    auto filling = grid->add<item>();
    filling->implicit_width = 20;
    filling->layout().fill_width = true;
    auto sibling = outer->add<item>();
    sibling->layout().minimum_width = 20;
    sibling->layout().preferred_width = 200;
    sibling->layout().fill_width = true;
    outer->polish_tree();
    REQUIRE(*grid->width >= 80 - .01f);
    REQUIRE(*filling->width >= 80 - .01f);
    REQUIRE(*sibling->x + *sibling->width <= *outer->width + .01f);
}

TEST_CASE("Explicit nested preferred or maximum caps the derived minimum",
          "[nested-layout-minimum]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 140;
    outer->spacing = 0;
    auto side = outer->add<column_layout>();
    auto wide = side->add<item>();
    wide->implicit_width = 100;
    wide->implicit_height = 10;
    auto rest = outer->add<item>();
    rest->implicit_width = 50;
    rest->layout().fill_width = true;

    SECTION("Non-filling preferred width")
    {
        side->layout().preferred_width = 60;
        side->layout().fill_width = false;
        outer->polish_tree();
        REQUIRE(side->width == Approx(60));
        REQUIRE(wide->width == Approx(100));
        REQUIRE(rest->x == Approx(60));
        REQUIRE(rest->width == Approx(80));
    }
    SECTION("Filling preferred width")
    {
        side->layout().preferred_width = 60;
        outer->polish_tree();
        // Qt snaps these shares to whole pixels: 76 and 64.
        REQUIRE(side->width == Approx(76).margin(.5));
        REQUIRE(rest->x == Approx(76).margin(.5));
        REQUIRE(rest->width == Approx(64).margin(.5));
    }
    SECTION("Maximum width")
    {
        side->layout().maximum_width = 60;
        outer->polish_tree();
        REQUIRE(side->width == Approx(60));
        REQUIRE(wide->width == Approx(100));
        REQUIRE(rest->x == Approx(60));
        REQUIRE(rest->width == Approx(80));
    }
}

TEST_CASE("Explicit nested minimum overrides derived bounds and can reset",
          "[nested-layout-minimum]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 200;
    outer->spacing = 0;
    auto nested = outer->add<row_layout>();
    nested->layout().preferred_width = 100;
    nested->layout().minimum_width = 120;
    auto child = nested->add<item>();
    child->layout().minimum_width = 100;
    child->layout().preferred_width = 100;
    child->layout().fill_width = true;
    auto sibling = outer->add<item>();
    sibling->layout().minimum_width = 20;
    sibling->layout().preferred_width = 300;
    sibling->layout().fill_width = true;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(120));
    REQUIRE(nested->layout().minimum_width == Approx(120));
    nested->layout().minimum_width = -1;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(100));
    REQUIRE(nested->layout().minimum_width == Approx(-1));
    nested->layout().minimum_width = 0;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(61).margin(1.05));
    REQUIRE(nested->layout().minimum_width == Approx(0));
    nested->layout().minimum_width = -1;
    child->visible = false;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(61).margin(1.05));
    child->visible = true;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(100));
}

TEST_CASE("Explicit nested preferred and minimum widen the derived maximum "
          "like Qt Quick",
          "[nested-layout-maximum]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 800;
    outer->spacing = 0;
    auto nested = outer->add<column_layout>();
    auto wide_child = nested->add<item>();
    wide_child->implicit_width = 63;
    wide_child->implicit_height = 20;
    auto narrow_child = nested->add<item>();
    narrow_child->implicit_width = 50;
    narrow_child->implicit_height = 20;
    auto sibling = outer->add<item>();
    sibling->layout().fill_width = true;

    outer->polish_tree();
    REQUIRE(nested->width == Approx(63));

    nested->layout().preferred_width = 130;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(130));
    REQUIRE(sibling->x == Approx(130));

    nested->layout().maximum_width = 100;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(100));

    nested->layout().maximum_width = -1;
    nested->layout().preferred_width = -1;
    nested->layout().minimum_width = 130;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(130));
}

TEST_CASE("Explicit maximum below an explicit minimum wins",
          "[conflicting-hints]")
{
    SECTION("row_layout")
    {
        auto layout = make_ptr<row_layout>();
        layout->width = 400;
        layout->height = 100;
        layout->spacing = 0;
        auto filling = layout->add<item>();
        filling->implicit_width = 40;
        filling->implicit_height = 30;
        filling->layout().minimum_width = 80;
        filling->layout().maximum_width = 50;
        filling->layout().fill_width = true;
        filling->layout().minimum_height = 40;
        filling->layout().maximum_height = 20;
        filling->layout().fill_height = true;
        auto fixed = layout->add<item>();
        fixed->implicit_width = 40;
        fixed->implicit_height = 30;
        fixed->layout().minimum_width = 80;
        fixed->layout().maximum_width = 50;
        auto clamped = layout->add<item>();
        clamped->implicit_width = 40;
        clamped->implicit_height = 30;
        clamped->layout().minimum_width = 30;
        clamped->layout().preferred_width = 20;
        clamped->layout().maximum_width = 10;
        clamped->layout().fill_width = true;
        layout->polish_tree();
        REQUIRE(layout->implicit_width == Approx(110));
        REQUIRE(layout->implicit_height == Approx(30));
        REQUIRE(filling->width == Approx(50));
        REQUIRE(filling->height == Approx(20));
        REQUIRE(fixed->width == Approx(50));
        REQUIRE(clamped->width == Approx(10));
    }
    SECTION("grid_layout")
    {
        auto grid = make_ptr<grid_layout>();
        grid->width = 300;
        grid->height = 100;
        grid->column_spacing = 0;
        grid->row_spacing = 0;
        grid->columns = 2;
        auto filling = grid->add<item>();
        filling->implicit_width = 40;
        filling->implicit_height = 30;
        filling->layout().minimum_width = 80;
        filling->layout().maximum_width = 50;
        filling->layout().fill_width = true;
        filling->layout().minimum_height = 40;
        filling->layout().maximum_height = 20;
        filling->layout().fill_height = true;
        auto other = grid->add<item>();
        other->implicit_width = 30;
        other->implicit_height = 30;
        grid->polish_tree();
        REQUIRE(grid->implicit_width == Approx(80));
        REQUIRE(grid->implicit_height == Approx(30));
        REQUIRE(filling->width == Approx(50));
        REQUIRE(filling->height == Approx(20));
        REQUIRE(filling->y == Approx(40));
    }
}

TEST_CASE("linear layouts round implicit sizes and cell minimums up")
{
    // Measured with Qt Quick Layouts 6.10.
    auto layout = make_ptr<column_layout>();
    layout->spacing = 0;
    auto fixed = layout->add<item>();
    fixed->implicit_width = 10.3f;
    fixed->implicit_height = 10.3f;
    auto filling = layout->add<item>();
    filling->implicit_width = 10;
    filling->implicit_height = 10.3f;
    filling->layout().fill_height = true;
    filling->layout().minimum_height = 5.2f;
    auto explicit_preferred = layout->add<item>();
    explicit_preferred->implicit_width = 3;
    explicit_preferred->implicit_height = 3;
    explicit_preferred->layout().preferred_height = 10.3f;

    layout->ensure_polished();

    REQUIRE(layout->implicit_width == Approx(11));
    REQUIRE(layout->implicit_height == Approx(33));
    REQUIRE(fixed->height == Approx(11));
    REQUIRE(fixed->width == Approx(11));
    REQUIRE(filling->y == Approx(11));
    REQUIRE(filling->height == Approx(11));
    REQUIRE(explicit_preferred->y == Approx(22));
    REQUIRE(explicit_preferred->height == Approx(10.3));
}

TEST_CASE("linear layouts with a negative size keep their children in place")
{
    auto layout = make_ptr<column_layout>();
    layout->width = 100;
    layout->spacing = 5;
    auto first = layout->add<item>();
    auto second = layout->add<item>();
    for (auto* child : {first.get(), second.get()})
    {
        child->implicit_width = 50;
        child->implicit_height = 20;
        child->layout().fill_width = true;
    }
    layout->ensure_polished();
    REQUIRE(*first->width == Approx(100));
    REQUIRE(*second->y == Approx(25));

    layout->width = -24;
    second->implicit_height = 30;
    layout->ensure_polished();
    CHECK(*layout->implicit_height == Approx(55));
    CHECK(*first->width == Approx(100));
    CHECK(*second->width == Approx(100));
    CHECK(*second->y == Approx(25));

    auto row = make_ptr<row_layout>();
    row->width = 100;
    row->height = -1;
    auto left = row->add<item>();
    auto right = row->add<item>();
    for (auto* cell : {left.get(), right.get()})
    {
        cell->implicit_width = 40;
        cell->implicit_height = 10;
    }
    row->ensure_polished();
    CHECK(*right->x == Approx(0));
    CHECK(*right->height == Approx(10));
    CHECK(*row->implicit_width == Approx(85));
}

TEMPLATE_TEST_CASE("A layout observes each child hint once after reparenting",
                   "[layout][ownership]", row_layout, column_layout)
{
    int changes = 0;
    auto first = make_ptr<TestType>();
    auto second = make_ptr<TestType>();
    auto child = make_ptr<item>();
    child->width = child->height = 50;
    first->add(child);
    first->polish_tree();
    first->visual_changed.connect([&] { ++changes; });

    for (int visit = 1; visit <= 3; ++visit)
    {
        second->add(child);
        first->polish_tree();
        second->polish_tree();
        first->add(child);
        second->polish_tree();
        first->polish_tree();

        changes = 0;
        child->implicit_width = visit;
        CHECK(changes == 1);
        changes = 0;
        child->implicit_height = visit;
        CHECK(changes == 1);
        changes = 0;
        child->layout().preferred_width = visit;
        CHECK(changes == 1);
    }
}
