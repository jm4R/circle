#include <array>
#include <catch2/catch.hpp>
#include <circle/grid_layout.hpp>
#include <circle/runtime.hpp>
using namespace circle;
TEST_CASE("Grid tracks keep item caps independent and match QML stretch",
          "[layout][grid-stretch-qml]")
{
    struct sample
    {
        int width, height;
        bool rtl;
        std::array<std::array<float, 4>, 6> geometry;
    };
    const sample cases[] = {{240,
                             160,
                             false,
                             {{{{0, 0, 69, 73}},
                               {{79, 0, 82, 73}},
                               {{171, 0, 69, 73}},
                               {{0, 85, 69, 75}},
                               {{79, 85, 82, 75}},
                               {{171, 85, 69, 75}}}}},
                            {420,
                             160,
                             false,
                             {{{{0, 0, 122, 73}},
                               {{132, 0, 178, 73}},
                               {{320, 0, 100, 73}},
                               {{0, 85, 90, 75}},
                               {{132, 85, 178, 75}},
                               {{320, 85, 100, 75}}}}},
                            {720,
                             160,
                             false,
                             {{{{0, 0, 150, 73}},
                               {{160, 0, 450, 73}},
                               {{620, 0, 100, 73}},
                               {{0, 85, 90, 75}},
                               {{160, 85, 260, 75}},
                               {{620, 85, 100, 75}}}}},
                            {900,
                             160,
                             false,
                             {{{{0, 0, 150, 73}},
                               {{160, 0, 500, 73}},
                               {{670, 0, 230, 73}},
                               {{0, 85, 90, 75}},
                               {{160, 85, 260, 75}},
                               {{670, 85, 200, 75}}}}},
                            {240,
                             320,
                             false,
                             {{{{0, 6, 69, 120}},
                               {{79, 6, 82, 120}},
                               {{171, 6, 69, 120}},
                               {{0, 187, 69, 90}},
                               {{79, 187, 82, 90}},
                               {{171, 187, 69, 90}}}}},
                            {420,
                             320,
                             false,
                             {{{{0, 6, 122, 120}},
                               {{132, 6, 178, 120}},
                               {{320, 6, 100, 120}},
                               {{0, 187, 90, 90}},
                               {{132, 187, 178, 90}},
                               {{320, 187, 100, 90}}}}},
                            {720,
                             320,
                             false,
                             {{{{0, 6, 150, 120}},
                               {{160, 6, 450, 120}},
                               {{620, 6, 100, 120}},
                               {{0, 187, 90, 90}},
                               {{160, 187, 260, 90}},
                               {{620, 187, 100, 90}}}}},
                            {900,
                             320,
                             false,
                             {{{{0, 6, 150, 120}},
                               {{160, 6, 500, 120}},
                               {{670, 6, 230, 120}},
                               {{0, 187, 90, 90}},
                               {{160, 187, 260, 90}},
                               {{670, 187, 200, 90}}}}},
                            {240,
                             160,
                             true,
                             {{{{171, 0, 69, 73}},
                               {{79, 0, 82, 73}},
                               {{0, 0, 69, 73}},
                               {{171, 85, 69, 75}},
                               {{79, 85, 82, 75}},
                               {{0, 85, 69, 75}}}}},
                            {420,
                             160,
                             true,
                             {{{{298, 0, 122, 73}},
                               {{110, 0, 178, 73}},
                               {{0, 0, 100, 73}},
                               {{330, 85, 90, 75}},
                               {{110, 85, 178, 75}},
                               {{0, 85, 100, 75}}}}},
                            {720,
                             160,
                             true,
                             {{{{570, 0, 150, 73}},
                               {{110, 0, 450, 73}},
                               {{0, 0, 100, 73}},
                               {{630, 85, 90, 75}},
                               {{300, 85, 260, 75}},
                               {{0, 85, 100, 75}}}}},
                            {900,
                             160,
                             true,
                             {{{{750, 0, 150, 73}},
                               {{240, 0, 500, 73}},
                               {{0, 0, 230, 73}},
                               {{810, 85, 90, 75}},
                               {{480, 85, 260, 75}},
                               {{30, 85, 200, 75}}}}},
                            {240,
                             320,
                             true,
                             {{{{171, 6, 69, 120}},
                               {{79, 6, 82, 120}},
                               {{0, 6, 69, 120}},
                               {{171, 187, 69, 90}},
                               {{79, 187, 82, 90}},
                               {{0, 187, 69, 90}}}}},
                            {420,
                             320,
                             true,
                             {{{{298, 6, 122, 120}},
                               {{110, 6, 178, 120}},
                               {{0, 6, 100, 120}},
                               {{330, 187, 90, 90}},
                               {{110, 187, 178, 90}},
                               {{0, 187, 100, 90}}}}},
                            {720,
                             320,
                             true,
                             {{{{570, 6, 150, 120}},
                               {{110, 6, 450, 120}},
                               {{0, 6, 100, 120}},
                               {{630, 187, 90, 90}},
                               {{300, 187, 260, 90}},
                               {{0, 187, 100, 90}}}}},
                            {900,
                             320,
                             true,
                             {{{{750, 6, 150, 120}},
                               {{240, 6, 500, 120}},
                               {{0, 6, 230, 120}},
                               {{810, 187, 90, 90}},
                               {{480, 187, 260, 90}},
                               {{30, 187, 200, 90}}}}}};
    const int index =
        GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
    const auto& c = cases[index];
    runtime host;
    auto grid = make_ptr<grid_layout>();
    grid->width = c.width;
    grid->height = c.height;
    grid->columns = 3;
    grid->column_spacing = 10;
    grid->row_spacing = 12;
    grid->layout_direction =
        c.rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    const float minimum[] = {40, 40, 40, 20, 50, 30},
                preferred[] = {100, 100, 100, 60, 120, 80},
                maximum[] = {150, 500, 500, 90, 260, 200};
    const int stretch[] = {1, 2, 0, -1, -1, -1};
    std::array<item_ptr, 6> items;
    for (int i = 0; i < 6; ++i)
    {
        auto child = grid->add<item>();
        items[i] = child;
        auto& h = child->layout();
        h.fill_width = h.fill_height = true;
        h.minimum_width = minimum[i];
        h.preferred_width = preferred[i];
        h.maximum_width = maximum[i];
        h.horizontal_stretch_factor = stretch[i];
        h.minimum_height = i < 3 ? 40 : 30;
        h.preferred_height = i < 3 ? 70 : 50;
        h.maximum_height = i < 3 ? 120 : 90;
        h.vertical_stretch_factor = i < 3 ? 1 : 3;
    }
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(340));
    CHECK(*grid->implicit_height == Approx(132));
    CHECK(grid->layout().effective_maximum_width() == Approx(1170));
    CHECK(grid->layout().effective_maximum_height() == Approx(222));
    for (int i = 0; i < 6; ++i)
    {
        CAPTURE(index, i);
        CHECK(*items[i]->x == Approx(c.geometry[i][0]).margin(1.05));
        CHECK(*items[i]->y == Approx(c.geometry[i][1]).margin(1.05));
        CHECK(*items[i]->width == Approx(c.geometry[i][2]).margin(1.05));
        CHECK(*items[i]->height == Approx(c.geometry[i][3]).margin(1.05));
    }
}

TEST_CASE("Grid track maxima combine finite and unbounded item hints",
          "[layout][grid-track-caps]")
{
    struct sample
    {
        float a_preferred, b_preferred, a_maximum, b_maximum;
        bool a_fill;
        float preferred, maximum, a_width, b_width;
    };
    const sample cases[] = {{100, 60, 150, 90, true, 100, 150, 150, 90},
                            {100, 200, 150, -1, true, 200, -1, 150, 400},
                            {30, 100, -1, -1, false, 100, -1, 30, 400},
                            {0, 100, -1, -1, false, 100, -1, 0, 400},
                            {200, 100, -1, 100, true, 200, -1, 400, 100},
                            {60, 100, 90, 150, true, 100, 150, 90, 150}};
    const int index = GENERATE(0, 1, 2, 3, 4, 5);
    const auto& c = cases[index];
    runtime host;
    auto grid = make_ptr<grid_layout>();
    grid->columns = 1;
    grid->width = 400;
    grid->height = 80;
    auto a = grid->add<item>();
    auto b = grid->add<item>();
    a->implicit_width = c.a_preferred;
    b->implicit_width = c.b_preferred;
    a->implicit_height = b->implicit_height = 20;
    a->layout().fill_width = c.a_fill;
    b->layout().fill_width = true;
    a->layout().maximum_width = c.a_maximum;
    b->layout().maximum_width = c.b_maximum;
    grid->polish_tree();
    CHECK(*grid->implicit_width == Approx(c.preferred));
    CHECK(grid->layout().effective_maximum_width() == Approx(c.maximum));
    CHECK(*a->width == Approx(c.a_width));
    CHECK(*b->width == Approx(c.b_width));
}

TEST_CASE("Grid RTL alignment retains physical side margins like QML",
          "[layout][grid-alignment-qml]")
{
    const auto alignment = GENERATE(as<std::uint32_t>{}, align_none, align_left,
                                    align_hcenter, align_right);
    const bool rtl = GENERATE(false, true);
    runtime host;
    auto grid = make_ptr<grid_layout>();
    grid->columns = 1;
    grid->width = 100;
    grid->height = 30;
    grid->column_spacing = 0;
    grid->layout_direction =
        rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    auto child = grid->add<item>();
    child->implicit_width = 30;
    child->implicit_height = 10;
    child->layout().left_margin = 10;
    child->layout().right_margin = 20;
    child->layout().alignment = alignment;
    grid->polish_tree();
    const float expected = alignment == align_hcenter          ? 30
                           : (alignment == align_right) == rtl ? 10
                                                               : 50;
    CHECK(*child->x == Approx(expected));
    CHECK(*child->width == Approx(30));
}
