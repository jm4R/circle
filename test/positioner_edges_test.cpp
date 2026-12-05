#include "sk_color_pixel.hpp"
#include <array>
#include <catch2/catch.hpp>
#include <circle/column.hpp>
#include <circle/flow.hpp>
#include <circle/grid.hpp>
#include <circle/rectangle.hpp>
#include <circle/row.hpp>
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>
#include <initializer_list>
#include <limits>
#include <type_traits>
#include <vector>

using namespace circle;
namespace {
struct child_position
{
    int x, y;
};
struct expected_panel
{
    int width, height, left, right, top, bottom;
    std::array<child_position, 6> children;
};
// Qt Quick 6.10.3, six children over ten successive geometry/padding states.
const expected_panel reference[4][10] = {
    {
        {188,
         39,
         22,
         8,
         5,
         8,
         {{{22, 7}, {7, 3}, {11, 4}, {15, 5}, {80, 11}, {122, 12}}}},
        {320,
         39,
         22,
         8,
         5,
         8,
         {{{22, 7}, {80, 8}, {118, 9}, {162, 10}, {212, 11}, {254, 12}}}},
        {220,
         37,
         22,
         8,
         5,
         8,
         {{{22, 7}, {22, 8}, {60, 9}, {104, 10}, {212, 11}, {154, 12}}}},
        {226,
         43,
         22,
         14,
         5,
         14,
         {{{22, 7}, {22, 8}, {60, 9}, {104, 10}, {212, 11}, {154, 12}}}},
        {242,
         46,
         22,
         30,
         5,
         17,
         {{{22, 7}, {22, 8}, {60, 9}, {104, 10}, {212, 11}, {154, 12}}}},
        {242,
         46,
         22,
         30,
         5,
         17,
         {{{22, 7}, {278, 8}, {234, 9}, {184, 10}, {212, 11}, {120, 12}}}},
        {242,
         46,
         22,
         30,
         5,
         17,
         {{{22, 7}, {278, 8}, {234, 9}, {184, 10}, {212, 11}, {120, 12}}}},
        {234,
         48,
         22,
         30,
         5,
         17,
         {{{258, 7}, {220, 8}, {234, 9}, {170, 10}, {128, 11}, {120, 12}}}},
        {52,
         22,
         22,
         30,
         5,
         17,
         {{{258, 7}, {220, 8}, {234, 9}, {170, 10}, {128, 11}, {120, 12}}}},
        {342,
         48,
         22,
         30,
         5,
         17,
         {{{22, 7}, {80, 8}, {118, 9}, {162, 10}, {212, 11}, {254, 12}}}},
    },
    {
        {88,
         87,
         22,
         8,
         5,
         8,
         {{{25, 5}, {7, 3}, {11, 4}, {15, 5}, {41, 31}, {45, 63}}}},
        {88,
         169,
         22,
         8,
         5,
         8,
         {{{25, 5}, {29, 31}, {33, 55}, {37, 83}, {41, 113}, {45, 145}}}},
        {88,
         111,
         22,
         8,
         5,
         8,
         {{{25, 5}, {29, 5}, {33, 29}, {37, 57}, {41, 113}, {45, 87}}}},
        {94,
         117,
         22,
         14,
         5,
         14,
         {{{25, 5}, {29, 5}, {33, 29}, {37, 57}, {41, 113}, {45, 87}}}},
        {110,
         120,
         22,
         30,
         5,
         17,
         {{{25, 5}, {29, 5}, {33, 29}, {37, 57}, {41, 113}, {45, 87}}}},
        {110,
         120,
         22,
         30,
         5,
         17,
         {{{25, 5}, {29, 5}, {33, 29}, {37, 57}, {41, 113}, {45, 87}}}},
        {110,
         120,
         22,
         30,
         5,
         17,
         {{{25, 5}, {29, 5}, {33, 29}, {37, 57}, {41, 113}, {45, 87}}}},
        {104,
         128,
         22,
         30,
         5,
         17,
         {{{25, 5}, {29, 31}, {33, 29}, {37, 55}, {41, 85}, {45, 87}}}},
        {52,
         22,
         22,
         30,
         5,
         17,
         {{{25, 5}, {29, 31}, {33, 29}, {37, 55}, {41, 85}, {45, 87}}}},
        {110,
         178,
         22,
         30,
         5,
         17,
         {{{25, 5}, {29, 31}, {33, 55}, {37, 83}, {41, 113}, {45, 145}}}},
    },
    {
        {188,
         45,
         22,
         8,
         5,
         8,
         {{{22, 5}, {7, 3}, {11, 4}, {15, 5}, {80, 5}, {122, 5}}}},
        {188,
         67,
         22,
         8,
         5,
         8,
         {{{22, 5}, {80, 5}, {122, 5}, {22, 33}, {80, 33}, {122, 33}}}},
        {182,
         59,
         22,
         8,
         5,
         8,
         {{{22, 5}, {22, 5}, {86, 5}, {130, 5}, {80, 33}, {22, 35}}}},
        {188,
         65,
         22,
         14,
         5,
         14,
         {{{22, 5}, {22, 5}, {86, 5}, {130, 5}, {80, 33}, {22, 35}}}},
        {204,
         68,
         22,
         30,
         5,
         17,
         {{{22, 5}, {22, 5}, {86, 5}, {130, 5}, {80, 33}, {22, 35}}}},
        {204,
         68,
         22,
         30,
         5,
         17,
         {{{22, 5}, {278, 5}, {208, 5}, {158, 5}, {80, 33}, {252, 35}}}},
        {160,
         74,
         22,
         30,
         5,
         17,
         {{{22, 5}, {278, 5}, {272, 35}, {222, 5}, {80, 33}, {208, 35}}}},
        {160,
         78,
         22,
         30,
         5,
         17,
         {{{258, 5}, {278, 35}, {272, 35}, {208, 5}, {216, 35}, {208, 35}}}},
        {64,
         22,
         22,
         30,
         5,
         17,
         {{{258, 5}, {278, 35}, {272, 35}, {208, 5}, {216, 35}, {208, 35}}}},
        {210,
         76,
         22,
         30,
         5,
         17,
         {{{22, 5}, {80, 5}, {122, 5}, {22, 33}, {80, 33}, {122, 33}}}},
    },
    {
        {188,
         39,
         22,
         8,
         5,
         8,
         {{{22, 5}, {7, 3}, {11, 4}, {15, 5}, {80, 5}, {122, 5}}}},
        {180,
         67,
         22,
         8,
         5,
         8,
         {{{22, 5}, {80, 5}, {118, 5}, {22, 33}, {72, 33}, {114, 33}}}},
        {156,
         59,
         22,
         8,
         5,
         8,
         {{{22, 5}, {22, 5}, {60, 5}, {104, 5}, {72, 33}, {22, 35}}}},
        {162,
         65,
         22,
         14,
         5,
         14,
         {{{22, 5}, {22, 5}, {60, 5}, {104, 5}, {72, 33}, {22, 35}}}},
        {178,
         68,
         22,
         30,
         5,
         17,
         {{{22, 5}, {22, 5}, {60, 5}, {104, 5}, {72, 33}, {22, 35}}}},
        {178,
         68,
         22,
         30,
         5,
         17,
         {{{22, 5}, {138, 5}, {94, 5}, {44, 5}, {72, 33}, {112, 35}}}},
        {110,
         120,
         22,
         30,
         5,
         17,
         {{{22, 5}, {138, 5}, {132, 29}, {126, 57}, {72, 33}, {112, 87}}}},
        {104,
         128,
         22,
         30,
         5,
         17,
         {{{118, 5}, {138, 31}, {132, 29}, {126, 55}, {134, 85}, {112, 87}}}},
        {52,
         22,
         22,
         30,
         5,
         17,
         {{{118, 5}, {138, 31}, {132, 29}, {126, 55}, {134, 85}, {112, 87}}}},
        {186,
         98,
         22,
         30,
         5,
         17,
         {{{22, 5}, {80, 5}, {118, 5}, {22, 33}, {72, 33}, {22, 65}}}},
    },
};
template <class Pos>
void advance(Pos& p, std::array<tracking_ptr<item>, 6>& t, int stage)
{
    if (stage == 1)
    {
        t[1]->width = 32;
        t[2]->height = 22;
        t[3]->visible = true;
    }
    if (stage == 2)
    {
        t[0]->visible = false;
        t[4]->width = 0;
    }
    if (stage == 3)
    {
        p.padding = 14;
    }
    if (stage == 4)
    {
        p.right_padding = 30;
        p.bottom_padding = 17;
    }
    if (stage == 5)
    {
        p.layout_direction = positioner::right_to_left;
    }
    if constexpr (std::is_same_v<Pos, grid> || std::is_same_v<Pos, flow>)
    {
        if (stage == 6)
        {
            p.flow = Pos::top_to_bottom;
        }
    }
    if (stage == 7)
    {
        t[0]->visible = true;
        t[4]->width = 36;
        t[5]->visible = false;
        t[2]->height = 0;
    }
    if (stage == 8)
    {
        for (auto& child : t)
        {
            child->visible = false;
        }
    }
    if (stage == 9)
    {
        for (auto& child : t)
        {
            child->visible = true;
        }
        t[1]->width = 32;
        t[2]->height = 22;
        p.padding = 4;
        p.layout_direction = positioner::left_to_right;
        if constexpr (std::is_same_v<Pos, grid> || std::is_same_v<Pos, flow>)
        {
            p.flow = Pos::left_to_right;
        }
    }
}
} // namespace
TEMPLATE_TEST_CASE(
    "Positioners match QML geometry through excluded-child and padding changes",
    "[positioner][positioner-edges]", row, column, grid, flow)
{
    constexpr int panel = std::is_same_v<TestType, row>      ? 0
                          : std::is_same_v<TestType, column> ? 1
                          : std::is_same_v<TestType, grid>   ? 2
                                                             : 3;
    auto p = make_ptr<TestType>();
    p->width = panel == 3 ? 200 : 340;
    p->height = 186;
    p->spacing = 6;
    p->padding = 8;
    p->left_padding = 22;
    p->top_padding = 5;
    if constexpr (std::is_same_v<TestType, grid>)
    {
        p->rows = 2;
        p->columns = 3;
    }
    std::array<tracking_ptr<item>, 6> children;
    const int widths[]{52, 0, 38, 44, 36, 58}, heights[]{20, 18, 0, 24, 26, 16};
    for (int i = 0; i < 6; ++i)
    {
        auto t = p->template add<item>();
        t->width = widths[i];
        t->height = heights[i];
        t->x = 3 + 4 * i;
        t->y = 2 + i;
        t->visible = i != 3;
        children[i] = t;
    }
    for (int stage = 0; stage < 10; ++stage)
    {
        CAPTURE(panel, stage);
        if (stage)
        {
            advance(*p, children, stage);
        }
        p->polish_tree();
        auto& e = reference[panel][stage];
        CHECK(*p->implicit_width == e.width);
        CHECK(*p->implicit_height == e.height);
        CHECK(*p->left_padding == e.left);
        CHECK(*p->right_padding == e.right);
        CHECK(*p->top_padding == e.top);
        CHECK(*p->bottom_padding == e.bottom);
        for (int i = 0; i < 6; ++i)
        {
            CAPTURE(i);
            CHECK(*children[i]->x == e.children[i].x);
            CHECK(*children[i]->y == e.children[i].y);
        }
    }
}
TEMPLATE_TEST_CASE(
    "Positioner side padding keeps explicit equal values and custom bindings",
    "[positioner][positioner-edges]", row, column, grid, flow)
{
    auto p = make_ptr<TestType>();
    p->padding = 8;
    p->left_padding = 8;
    property<unit> top{3};
    p->top_padding = BIND_EQ(top);
    p->padding = 20;
    CHECK(*p->left_padding == 8);
    CHECK(*p->right_padding == 20);
    CHECK(*p->top_padding == 3);
    CHECK(*p->bottom_padding == 20);
    top = 7;
    CHECK(*p->top_padding == 7);
}
TEMPLATE_TEST_CASE("Positioners cull excluded subtrees without changing "
                   "visible or stale parents",
                   "[positioner][positioner-edges]", row, column, grid, flow)
{
    auto p = make_ptr<TestType>();
    p->width = 100;
    p->height = 100;
    auto empty = p->template add<item>();
    empty->width = 0;
    empty->height = 20;
    auto ink = empty->template add<rectangle>();
    ink->x = 10;
    ink->y = 10;
    ink->width = 20;
    ink->height = 20;
    ink->color = red;
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(100, 100));
    REQUIRE(surface);
    gfx::context context;
    context.canvas = surface->getCanvas();
    context.surface = surface.get();
    auto painted = [&](item& root) {
        surface->getCanvas()->clear(SK_ColorWHITE);
        root.polish_tree();
        root.render(context);
        SkColor pixel{};
        REQUIRE(surface->readPixels(sk_color_pixel_info(), &pixel,
                                    sizeof(pixel), 15, 15));
        return pixel;
    };
    CHECK(painted(*p) == SK_ColorWHITE);
    CHECK(*empty->visible);
    empty->width = 30;
    CHECK(painted(*p) == SK_ColorRED);
    empty->height = 0;
    CHECK(painted(*p) == SK_ColorWHITE);
    CHECK(*empty->visible);
    auto other = make_ptr<item>();
    other->add(empty);
    CHECK(painted(*other) == SK_ColorRED);
    auto retained = make_ptr<item>();
    retained->height = 20;
    auto stain = retained->template add<rectangle>();
    stain->width = 20;
    stain->height = 20;
    stain->color = red;
    p->add(object::tracking_from(retained.get()));
    p->polish_tree();
    p = nullptr;
    CHECK(painted(*retained) == SK_ColorRED);
}

TEST_CASE("Grid measures trailing empty tracks without allocating the "
          "configured capacity",
          "[positioner][positioner-edges]")
{
    auto p = make_ptr<grid>();
    const int maximum = std::numeric_limits<int>::max();
    p->columns = maximum;
    p->rows = maximum;
    p->spacing = 2;
    p->left_padding = 3;
    p->right_padding = 5;
    p->top_padding = 7;
    p->bottom_padding = 11;
    auto child = p->add<item>();
    child->width = 10;
    child->height = 20;
    SECTION("LeftToRight")
    {
        p->polish_tree();
        CHECK(*p->implicit_width == 20);
        CHECK(*p->implicit_height ==
              Approx(38.f + 2.f * static_cast<float>(maximum - 1)));
    }
    SECTION("TopToBottom")
    {
        p->flow = grid::top_to_bottom;
        p->polish_tree();
        CHECK(*p->implicit_width ==
              Approx(18.f + 2.f * static_cast<float>(maximum - 1)));
        CHECK(*p->implicit_height == 40);
    }
}

namespace {
struct sized_child
{
    unit width, height;
    unit x, y;
};

template <typename Positioner>
void check_children(Positioner& p, std::initializer_list<sized_child> children,
                    unit implicit_width, unit implicit_height)
{
    std::vector<tracking_ptr<item>> items;
    for (const auto& child : children)
    {
        auto value = p.template add<item>();
        value->width = child.width;
        value->height = child.height;
        items.push_back(value);
    }
    p.polish_tree();
    int index = 0;
    for (const auto& child : children)
    {
        CAPTURE(index);
        CHECK(*items[index]->x == child.x);
        CHECK(*items[index]->y == child.y);
        ++index;
    }
    CHECK(*p.implicit_width == implicit_width);
    CHECK(*p.implicit_height == implicit_height);
}
} // namespace

// Qt Quick 6.10.3 positioners skip only a width or height of exactly zero;
// a negative size takes part (and moves the following children back).
TEST_CASE("Positioners place children of negative size",
          "[positioner][positioner-edges]")
{
    SECTION("Row")
    {
        auto p = make_ptr<row>();
        p->spacing = 5;
        check_children(*p,
                       {{10, 10, 0, 0},
                        {-10, 10, 15, 0},
                        {10, -7, 10, 0},
                        {10, 10, 25, 0}},
                       35, 10);
    }
    SECTION("Row right to left")
    {
        auto p = make_ptr<row>();
        p->spacing = 5;
        p->width = 100;
        p->layout_direction = positioner::right_to_left;
        check_children(*p, {{10, 10, 90, 0}, {-10, 10, 95, 0}, {10, 10, 80, 0}},
                       20, 10);
    }
    SECTION("Row of negative children only")
    {
        auto p = make_ptr<row>();
        p->spacing = 5;
        check_children(*p, {{-10, -10, 0, 0}, {-10, -10, -5, 0}}, -15, 0);
    }
    SECTION("Column")
    {
        auto p = make_ptr<column>();
        p->spacing = 5;
        check_children(*p,
                       {{10, 10, 0, 0},
                        {-20, 10, 0, 15},
                        {10, -10, 0, 30},
                        {10, 10, 0, 25}},
                       10, 35);
    }
    SECTION("Column of a negative child only")
    {
        auto p = make_ptr<column>();
        p->spacing = 5;
        check_children(*p, {{-10, -10, 0, 0}}, 0, -10);
    }
    SECTION("Grid")
    {
        auto p = make_ptr<grid>();
        p->columns = 2;
        p->spacing = 5;
        check_children(*p,
                       {{10, 10, 0, 0},
                        {-20, 10, 15, 0},
                        {10, -10, 0, 15},
                        {10, 10, 15, 15}},
                       25, 25);
    }
    SECTION("Grid right to left")
    {
        auto p = make_ptr<grid>();
        p->columns = 2;
        p->spacing = 5;
        p->width = 50;
        p->layout_direction = positioner::right_to_left;
        check_children(
            *p, {{10, 10, 40, 0}, {-20, 10, 55, 0}, {10, 10, 40, 15}}, 15, 25);
    }
    SECTION("Flow")
    {
        auto p = make_ptr<flow>();
        p->width = 30;
        p->spacing = 5;
        check_children(*p,
                       {{10, 10, 0, 0},
                        {-20, 10, 15, 0},
                        {10, -10, 0, 0},
                        {30, 10, 0, 15}},
                       30, 25);
    }
    SECTION("Flow with a negative child on the last line")
    {
        auto p = make_ptr<flow>();
        p->width = 30;
        p->spacing = 5;
        p->padding = 2;
        check_children(*p, {{20, 10, 2, 2}, {20, -10, 2, 17}}, 24, 14);
    }
    SECTION("Flow top to bottom")
    {
        auto p = make_ptr<flow>();
        p->height = 30;
        p->spacing = 5;
        p->flow = flow::top_to_bottom;
        check_children(*p, {{10, 20, 0, 0}, {-10, 20, 15, 0}}, 10, 20);
    }
}
