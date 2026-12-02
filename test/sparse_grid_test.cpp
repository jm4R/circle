#include <array>
#include <catch2/catch.hpp>
#include <circle/grid_layout.hpp>
#include <circle/runtime.hpp>
using namespace circle;
TEST_CASE("Sparse grid tracks and spans match QML after visibility changes",
          "[layout][grid-sparse-qml]")
{
    struct rect
    {
        int index;
        float x, y, width, height;
    };
    struct sample
    {
        int mode, width;
        bool hidden;
        std::array<float, 4> hints;
        std::array<rect, 3> expected;
    };
    const sample cases[] = {
        {0,
         240,
         false,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         240,
         false,
         {250, 122, 430, 192},
         {{{1, 0, 0, 87, 48}, {2, 97, 60, 143, 72}, {-1, 0, 0, 0, 0}}}},
        {2,
         240,
         false,
         {300, 94, 480, 120},
         {{{3, 0, 2, 240, 38}, {4, 0, 58, 79, 70}, {5, 114, 58, 126, 70}}}},
        {0,
         420,
         false,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         420,
         false,
         {250, 122, 430, 192},
         {{{1, 0, 0, 154, 48}, {2, 164, 60, 256, 72}, {-1, 0, 0, 0, 0}}}},
        {2,
         420,
         false,
         {300, 94, 480, 120},
         {{{3, 0, 2, 420, 38}, {4, 0, 58, 120, 70}, {5, 238, 58, 182, 70}}}},
        {0,
         720,
         false,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         720,
         false,
         {250, 122, 430, 192},
         {{{1, 0, 0, 160, 48}, {2, 280, 60, 260, 72}, {-1, 0, 0, 0, 0}}}},
        {2,
         720,
         false,
         {300, 94, 480, 120},
         {{{3, 0, 2, 480, 38}, {4, 0, 58, 120, 70}, {5, 458, 58, 200, 70}}}},
        {0,
         900,
         false,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         900,
         false,
         {250, 122, 430, 192},
         {{{1, 0, 0, 160, 48}, {2, 349, 60, 260, 72}, {-1, 0, 0, 0, 0}}}},
        {2,
         900,
         false,
         {300, 94, 480, 120},
         {{{3, 0, 2, 480, 38}, {4, 0, 58, 120, 70}, {5, 575, 58, 200, 70}}}},
        {0,
         240,
         true,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         240,
         true,
         {90, 44, 160, 80},
         {{{1, 0, 26, 160, 80}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {2,
         240,
         true,
         {300, 94, 480, 120},
         {{{3, 0, 2, 240, 38}, {4, 0, 58, 120, 70}, {-1, 0, 0, 0, 0}}}},
        {0,
         420,
         true,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         420,
         true,
         {90, 44, 160, 80},
         {{{1, 0, 26, 160, 80}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {2,
         420,
         true,
         {300, 94, 480, 120},
         {{{3, 0, 2, 420, 38}, {4, 0, 58, 120, 70}, {-1, 0, 0, 0, 0}}}},
        {0,
         720,
         true,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         720,
         true,
         {90, 44, 160, 80},
         {{{1, 0, 26, 160, 80}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {2,
         720,
         true,
         {300, 94, 480, 120},
         {{{3, 0, 2, 480, 38}, {4, 0, 58, 120, 70}, {-1, 0, 0, 0, 0}}}},
        {0,
         900,
         true,
         {100, 60, 200, 100},
         {{{0, 0, 16, 200, 100}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {1,
         900,
         true,
         {90, 44, 160, 80},
         {{{1, 0, 26, 160, 80}, {-1, 0, 0, 0, 0}, {-1, 0, 0, 0, 0}}}},
        {2,
         900,
         true,
         {300, 94, 480, 120},
         {{{3, 0, 2, 480, 38}, {4, 0, 58, 120, 70}, {-1, 0, 0, 0, 0}}}}};
    const int index = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
                               15, 16, 17, 18, 19, 20, 21, 22, 23);
    const bool rtl = GENERATE(false, true);
    const auto& c = cases[index];
    runtime host;
    auto grid = make_ptr<grid_layout>();
    grid->width = c.width;
    grid->height = 132;
    grid->columns = grid->rows = 3;
    grid->column_spacing = 10;
    grid->row_spacing = 12;
    grid->layout_direction =
        rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    const int rows[] = {2, 0, 2, 0, 2, 2}, columns[] = {2, 0, 2, 0, 0, 2};
    const float minimum[] = {40, 40, 50, 180, 30, 40},
                preferred[] = {100, 90, 150, 300, 70, 130},
                maximum[] = {200, 160, 260, 480, 120, 200};
    const float min_height[] = {30, 24, 30, 38, 24, 24},
                pref_height[] = {60, 44, 66, 38, 44, 44},
                max_height[] = {100, 80, 100, 38, 70, 70};
    std::array<item_ptr, 6> items;
    for (int i = 0; i < 6; ++i)
    {
        auto child = grid->add<item>();
        items[i] = child;
        child->visible = c.mode == 0 ? i == 0
                         : c.mode == 1
                             ? (i == 1 || (i == 2 && !c.hidden))
                             : (i == 3 || i == 4 || (i == 5 && !c.hidden));
        auto& h = child->layout();
        h.row = rows[i];
        h.column = columns[i];
        h.column_span = i == 3 ? 3 : 1;
        h.fill_width = true;
        h.fill_height = i != 3;
        h.minimum_width = minimum[i];
        h.preferred_width = preferred[i];
        h.maximum_width = maximum[i];
        h.minimum_height = min_height[i];
        h.preferred_height = pref_height[i];
        h.maximum_height = max_height[i];
        h.horizontal_stretch_factor = i == 3 ? 2 : -1;
    }
    grid->polish_tree();
    CAPTURE(index, rtl);
    CHECK(*grid->implicit_width == Approx(c.hints[0]).margin(.01));
    CHECK(*grid->implicit_height == Approx(c.hints[1]).margin(.01));
    CHECK(grid->layout().effective_maximum_width() ==
          Approx(c.hints[2]).margin(.01));
    CHECK(grid->layout().effective_maximum_height() ==
          Approx(c.hints[3]).margin(.01));
    for (int i = 0; i < 6; ++i)
    {
        bool expected = false;
        for (const auto& e : c.expected)
        {
            if (e.index == i)
            {
                expected = true;
            }
        }
        CHECK(*items[i]->visible == expected);
    }
    for (const auto& e : c.expected)
    {
        if (e.index < 0)
        {
            continue;
        }
        CAPTURE(e.index);
        auto child = items[e.index];
        CHECK(*child->x ==
              Approx(rtl ? c.width - e.x - e.width : e.x).margin(1.05));
        CHECK(*child->y == Approx(e.y).margin(1.05));
        CHECK(*child->width == Approx(e.width).margin(1.05));
        CHECK(*child->height == Approx(e.height).margin(1.05));
    }
}

TEST_CASE("Sparse grid indices do not reserve empty tracks",
          "[layout][grid-sparse-limits]")
{
    const int index = GENERATE(2, 24, 4095);
    const bool rtl = GENERATE(false, true);
    runtime host;
    auto grid = make_ptr<grid_layout>();
    grid->columns = grid->rows = index + 1;
    grid->width = 420;
    grid->height = 132;
    grid->column_spacing = 10;
    grid->row_spacing = 12;
    grid->layout_direction =
        rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    auto child = grid->add<item>();
    auto& h = child->layout();
    h.row = h.column = index;
    h.fill_width = h.fill_height = true;
    h.minimum_width = 40;
    h.preferred_width = 100;
    h.maximum_width = 200;
    h.minimum_height = 30;
    h.preferred_height = 60;
    h.maximum_height = 100;
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(100));
    CHECK(*grid->implicit_height == Approx(60));
    CHECK(grid->layout().effective_maximum_width() == Approx(200));
    CHECK(grid->layout().effective_maximum_height() == Approx(100));
    CHECK(*child->x == Approx(rtl ? 220 : 0));
    CHECK(*child->y == Approx(16));
    CHECK(*child->width == Approx(200));
    CHECK(*child->height == Approx(100));
    child->visible = false;
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(0));
    CHECK(*grid->implicit_height == Approx(0));
    CHECK(grid->layout().effective_maximum_width() == Approx(-1));
    CHECK(grid->layout().effective_maximum_height() == Approx(-1));
    child->visible = true;
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(100));
    CHECK(*grid->implicit_height == Approx(60));
    CHECK(*child->x == Approx(rtl ? 220 : 0));
}
TEST_CASE("A single grid span collapses equivalent tracks and survives hiding",
          "[layout][grid-sparse-limits]")
{
    const bool rtl = GENERATE(false, true);
    runtime host;
    auto grid = make_ptr<grid_layout>();
    grid->columns = grid->rows = 3;
    grid->width = 720;
    grid->height = 132;
    grid->column_spacing = 10;
    grid->row_spacing = 12;
    grid->layout_direction =
        rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    auto child = grid->add<item>();
    auto& h = child->layout();
    h.row = h.column = 0;
    h.row_span = h.column_span = 3;
    h.fill_width = h.fill_height = true;
    h.minimum_width = 180;
    h.preferred_width = 300;
    h.maximum_width = 480;
    h.minimum_height = 40;
    h.preferred_height = 60;
    h.maximum_height = 90;
    const auto verify = [&] {
        CHECK(*grid->implicit_width == Approx(300));
        CHECK(*grid->implicit_height == Approx(60));
        CHECK(grid->layout().effective_maximum_width() == Approx(480));
        CHECK(grid->layout().effective_maximum_height() == Approx(90));
        CHECK(*child->x == Approx(rtl ? 240 : 0));
        CHECK(*child->y == Approx(21));
        CHECK(*child->width == Approx(480));
        CHECK(*child->height == Approx(90));
    };
    grid->polish_tree();
    verify();
    child->visible = false;
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(0));
    CHECK(*grid->implicit_height == Approx(0));
    CHECK(grid->layout().effective_maximum_width() == Approx(-1));
    CHECK(grid->layout().effective_maximum_height() == Approx(-1));
    child->visible = true;
    grid->polish_tree();
    verify();
}
