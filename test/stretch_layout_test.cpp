#include <array>
#include <catch2/catch.hpp>
#include <circle/column_layout.hpp>
#include <circle/row_layout.hpp>
#include <circle/runtime.hpp>
using namespace circle;
TEST_CASE(
    "Linear stretch allocation matches QML through bounds and zero factors",
    "[layout][stretch-qml]")
{
    struct sample
    {
        int mode, width;
        std::array<float, 3> x, size, column_position;
    };
    const sample cases[] = {
        {0, 240, {0, 83, 167}, {73, 74, 73}, {0, 83, 167}},
        {1, 240, {0, 83, 167}, {73, 74, 73}, {0, 83, 167}},
        {2, 240, {0, 56, 142}, {46, 76, 98}, {0, 56, 142}},
        {0, 420, {0, 133, 320}, {123, 177, 100}, {0, 133, 320}},
        {1, 420, {0, 143, 287}, {133, 134, 133}, {0, 143, 287}},
        {2, 420, {0, 76, 232}, {66, 146, 188}, {0, 76, 232}},
        {0, 720, {0, 150, 620}, {140, 460, 100}, {0, 150, 620}},
        {1, 720, {0, 243, 487}, {233, 234, 233}, {0, 243, 487}},
        {2, 720, {0, 150, 420}, {140, 260, 300}, {0, 150, 420}},
        {0, 900, {0, 160, 670}, {150, 500, 230}, {0, 160, 670}},
        {1, 900, {0, 303, 607}, {293, 294, 293}, {0, 303, 607}},
        {2, 900, {0, 180, 560}, {150, 260, 300}, {10, 235, 580}}};
    const int index = GENERATE(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11);
    const int variant = GENERATE(0, 1, 2);
    const bool rtl = variant == 1;
    const bool vertical = variant == 2;
    const auto& c = cases[index];
    runtime host;
    ptr<linear_layout> row = vertical
                                 ? ptr<linear_layout>{make_ptr<column_layout>()}
                                 : ptr<linear_layout>{make_ptr<row_layout>()};
    row->width = vertical ? 82 : c.width;
    row->height = vertical ? c.width : 82;
    row->spacing = 10;
    row->layout_direction =
        rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    const float minimum[3][3] = {{40, 40, 40}, {40, 40, 40}, {30, 40, 50}};
    const float preferred[3][3] = {
        {100, 100, 100}, {100, 100, 100}, {60, 120, 180}};
    const float maximum[3][3] = {
        {150, 500, 500}, {500, 500, 500}, {150, 260, 300}};
    const int stretch[3][3] = {{1, 2, 0}, {0, 0, 0}, {1, 3, 2}};
    std::array<item_ptr, 3> items;
    for (int i = 0; i < 3; ++i)
    {
        auto child = row->add<item>();
        items[i] = child;
        (vertical ? child->implicit_width : child->implicit_height) = 64;
        auto& hints = child->layout();
        (vertical ? hints.fill_height : hints.fill_width) = true;
        (vertical ? hints.minimum_height : hints.minimum_width) =
            minimum[c.mode][i];
        (vertical ? hints.preferred_height : hints.preferred_width) =
            preferred[c.mode][i];
        (vertical ? hints.maximum_height : hints.maximum_width) =
            maximum[c.mode][i];
        (vertical ? hints.vertical_stretch_factor
                  : hints.horizontal_stretch_factor) = stretch[c.mode][i];
    }
    row->polish_tree();
    for (int i = 0; i < 3; ++i)
    {
        CAPTURE(index, rtl, vertical, i);
        const auto expected_position = vertical ? c.column_position[i]
                                       : rtl    ? c.width - c.x[i] - c.size[i]
                                                : c.x[i];
        CHECK((vertical ? *items[i]->y : *items[i]->x) ==
              Approx(expected_position).margin(1.05));
        CHECK((vertical ? *items[i]->height : *items[i]->width) ==
              Approx(c.size[i]).margin(1.05));
        CHECK((vertical ? *items[i]->x : *items[i]->y) ==
              Approx(vertical ? 0 : 9));
        CHECK((vertical ? *items[i]->width : *items[i]->height) == Approx(64));
    }
}

TEST_CASE("Linear RTL alignment preserves physical side margins",
          "[layout][stretch-margins]")
{
    const auto alignment = GENERATE(as<std::uint32_t>{}, align_none, align_left,
                                    align_hcenter, align_right);
    const bool rtl = GENERATE(false, true);
    runtime host;
    auto row = make_ptr<row_layout>();
    row->width = 100;
    row->height = 30;
    row->spacing = 0;
    row->layout_direction =
        rtl ? linear_layout::right_to_left : linear_layout::left_to_right;
    auto child = row->add<item>();
    child->implicit_width = 30;
    child->implicit_height = 10;
    child->layout().left_margin = 10;
    child->layout().right_margin = 20;
    child->layout().alignment = alignment;
    row->polish_tree();
    const float expected = alignment == align_hcenter          ? 30
                           : (alignment == align_right) == rtl ? 10
                                                               : 50;
    CHECK(*child->x == Approx(expected));
    CHECK(*child->width == Approx(30));
}
