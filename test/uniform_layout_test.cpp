#include <circle/column_layout.hpp>
#include <circle/grid_layout.hpp>
#include <circle/row_layout.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <array>
#include <type_traits>

using namespace circle;

namespace {
template <typename T>
ptr<T> uniform_layout(int mask)
{
    auto layout = make_ptr<T>();
    layout->width = mask & 64 ? 480 : 840;
    layout->height = 100;
    if constexpr (std::is_same_v<T, grid_layout>)
    {
        layout->columns = 3;
        layout->column_spacing = 12;
        layout->uniform_cell_widths = true;
    }
    else
    {
        layout->spacing = 12;
        layout->uniform_cell_sizes = true;
    }
    layout->layout_direction =
        mask & 16 ? linear_layout::right_to_left : linear_layout::left_to_right;
    const std::array<unit, 3> minimum{80, mask & 4 ? 220.f : 100.f, 60};
    const std::array<unit, 3> preferred{120, 180, 240};
    const std::array<unit, 3> maximum{mask & 2 ? 160.f : 360.f, 400, 440};
    for (int index = 0; index < 3; ++index)
    {
        auto child = layout->template add<item>();
        auto& hints = child->layout();
        hints.minimum_width = minimum[index];
        hints.preferred_width = preferred[index];
        hints.maximum_width = maximum[index];
        hints.fill_width = index != 0 || !(mask & 1);
        hints.minimum_height = 20;
        hints.preferred_height = 60;
        hints.maximum_height = 300;
        hints.fill_height = true;
        if (index == 0)
        {
            hints.left_margin = mask & 8 ? 16 : 0;
            hints.right_margin = mask & 8 ? 8 : 0;
            hints.alignment = mask & 32 ? align_center : align_none;
        }
    }
    layout->polish_tree();
    return layout;
}

template <typename T>
void verify_uniform(int mask, bool check_hints = true)
{
    INFO("mask=" << mask);
    auto layout = uniform_layout<T>(mask);
    const unit left = mask & 8 ? 16 : 0;
    const unit right = mask & 8 ? 8 : 0;
    const unit min_a = mask & 1 ? 120 : 80;
    const unit min_b = mask & 4 ? 220 : 100;
    const unit maximum_a = mask & 1 ? 120 : mask & 2 ? 160 : 360;
    const unit cell_min = std::max(min_a + left + right, min_b);
    const unit cell_max =
        std::max(cell_min, std::min(maximum_a + left + right, 400.f));
    const unit cell_pref =
        std::clamp((120 + left + right + std::max(180.f, min_b) + 240) / 3,
                   cell_min, cell_max);
    const unit cell = std::max(cell_min, (*layout->width - 24) / 3);
    for (int index = 0; index < 3; ++index)
    {
        auto child = layout->children()[index];
        const unit before = index == 0 ? left : 0;
        const unit after = index == 0 ? right : 0;
        const unit limit = index == 0 ? maximum_a : index == 1 ? 400 : 440;
        const unit width = std::min(cell - before - after, limit);
        const unit outer = width + before + after;
        const unit offset = index == 0 && (mask & 32) ? (cell - outer) / 2 : 0;
        const unit logical = index * (cell + 12) + offset;
        const unit x = mask & 16 ? *layout->width - logical - outer + before
                                 : logical + before;
        REQUIRE(*child->width == Approx(width));
        REQUIRE(*child->x == Approx(x));
    }
    if (check_hints)
    {
        REQUIRE(*layout->implicit_width == Approx(3 * cell_pref + 24));
        REQUIRE(layout->layout().effective_maximum_width() ==
                Approx(3 * cell_max + 24));
    }
}
} // namespace

TEST_CASE(
    "Uniform RowLayout matches Qt geometry and hints across control states",
    "[uniform-layout]")
{
    for (int mask = 0; mask < 128; ++mask)
    {
        verify_uniform<row_layout>(mask);
    }
}

TEST_CASE(
    "Uniform GridLayout matches Qt geometry and hints across control states",
    "[uniform-layout]")
{
    for (int mask = 0; mask < 128; ++mask)
    {
        verify_uniform<grid_layout>(mask);
    }
}

TEST_CASE("Uniform cells preserve fixed sizing margins and independent caps",
          "[uniform-layout]")
{
    SECTION("Fixed RowLayout child")
    {
        verify_uniform<row_layout>(1, false);
    }
    SECTION("Capped GridLayout child")
    {
        verify_uniform<grid_layout>(2, false);
    }
    SECTION("RowLayout cell includes margins")
    {
        verify_uniform<row_layout>(8, false);
    }
}

TEST_CASE("Uniform ColumnLayout keeps fixed heights centered in equal cells",
          "[uniform-layout]")
{
    auto column = make_ptr<column_layout>();
    column->height = 200;
    column->spacing = 10;
    column->uniform_cell_sizes = true;
    const std::array<unit, 3> preferred{20, 40, 60};
    for (int index = 0; index < 3; ++index)
    {
        auto child = column->add<item>();
        child->layout().minimum_height = 10;
        child->layout().preferred_height = preferred[index];
        child->layout().maximum_height = 100;
        child->layout().fill_height = index != 0;
    }
    column->polish_tree();
    REQUIRE(column->children()[0]->height == Approx(20));
    REQUIRE(column->children()[0]->y == Approx(20));
    REQUIRE(column->children()[1]->height == Approx(60));
    REQUIRE(column->children()[1]->y == Approx(70));
    REQUIRE(column->implicit_height == Approx(80));
    REQUIRE(column->layout().effective_maximum_height() == Approx(80));
}

TEST_CASE("Nested uniform layouts publish their common minimum and maximum",
          "[uniform-layout]")
{
    auto outer = make_ptr<row_layout>();
    outer->width = 840;
    outer->spacing = 20;
    ptr<item> nested;
    SECTION("RowLayout")
    {
        nested = ptr<item>{uniform_layout<row_layout>(1)};
    }
    SECTION("GridLayout")
    {
        nested = ptr<item>{uniform_layout<grid_layout>(1)};
    }
    outer->add(item::tracking_from(nested.get()));
    auto sibling = outer->add<item>();
    sibling->layout().minimum_width = 436;
    sibling->layout().preferred_width = 800;
    sibling->layout().fill_width = true;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(384));
    REQUIRE(nested->layout().effective_maximum_width() == Approx(384));
    REQUIRE(sibling->x == Approx(404));
    REQUIRE(*sibling->x + *sibling->width == Approx(840));

    // An explicit preferred width caps the derived minimum, as in Qt Quick.
    nested->layout().preferred_width = 200;
    sibling->layout().minimum_width = 20;
    outer->polish_tree();
    REQUIRE(nested->width == Approx(200));
    REQUIRE(nested->layout().effective_maximum_width() == Approx(384));
    REQUIRE(sibling->x == Approx(220));
    REQUIRE(*sibling->x + *sibling->width == Approx(840));
}
