#include <circle/anchors.hpp>
#include <circle/item.hpp>

#include <catch2/catch.hpp>

#include <string>

using namespace circle;

/*
 * NOTES:
 * - source margins doesn't count: everything is calculated based on its drawing
 *   area;
 * - margins doesn't have any meaning when adjacent anchor is not set;
 * - x property value is modified by anchors
 *
 */

TEST_CASE("anchors")
{
    auto it50 = make_ptr<item>();
    it50->width = 50;
    it50->height = 50;
    it50->x = 50;
    it50->y = 50;

    auto it = make_ptr<item>();

    SECTION("calculate x: as sibling")
    {
        SECTION("no horizontal")
        {
            it->x = 1000;
            REQUIRE(it->x == 1000);

            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;
            REQUIRE(it->x == 1000);
        }

        SECTION("left")
        {
            it->anchors.set_left(it50, anchors::left);
            REQUIRE(it->x == 50);

            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->x == 75);

            it->anchors.set_left(it50, anchors::right);
            REQUIRE(it->x == 100);
        }

        SECTION("left with margin")
        {
            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;

            it->anchors.set_left(it50, anchors::left);
            REQUIRE(it->x == 1050);

            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->x == 1075);

            it->anchors.set_left(it50, anchors::right);
            REQUIRE(it->x == 1100);
        }

        SECTION("horizontal center")
        {
            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;
            it->width = 10;

            it->anchors.set_horizontal_center(it50, anchors::left);
            REQUIRE(it->x == 45);

            it->anchors.set_horizontal_center(it50, anchors::horizontal_center);
            REQUIRE(it->x == 70);

            it->anchors.set_horizontal_center(it50, anchors::right);
            REQUIRE(it->x == 95);
        }

        SECTION("right")
        {
            it->width = 10;

            it->anchors.set_right(it50, anchors::left);
            REQUIRE(it->x == 40);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->x == 65);

            it->anchors.set_right(it50, anchors::right);
            REQUIRE(it->x == 90);
        }

        SECTION("right with margin")
        {
            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;
            it->width = 10;

            it->anchors.set_right(it50, anchors::left);
            REQUIRE(it->x == 40 - 10000);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->x == 65 - 10000);

            it->anchors.set_right(it50, anchors::right);
            REQUIRE(it->x == 90 - 10000);
        }

        SECTION("dynamic change")
        {
            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->x == 75);

            it50->width = 1000;
            REQUIRE(it->x == 550);

            property<unit> some = 1000;
            it50->width = BIND_EQ(some);
            REQUIRE(it->x == 550);

            some = 2000;
            REQUIRE(it->x == 1050);
        }

        SECTION("size set after anchor")
        {
            it->anchors.set_right(it50, anchors::right);
            it->width = 10;
            REQUIRE(it->x == 90);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->x == 65);

            it->anchors.clear();
            it->anchors.set_horizontal_center(it50, anchors::horizontal_center);
            REQUIRE(it->x == 70);
        }
    }

    SECTION("calculate x: as child")
    {
        it->parent = it50;

        SECTION("no horizontal")
        {
            it->x = 1000;
            REQUIRE(it->x == 1000);

            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;
            REQUIRE(it->x == 1000);
        }

        SECTION("left")
        {
            it->anchors.set_left(it50, anchors::left);
            REQUIRE(it->x == 0);

            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->x == 25);

            it->anchors.set_left(it50, anchors::right);
            REQUIRE(it->x == 50);
        }

        SECTION("left with margin")
        {
            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;

            it->anchors.set_left(it50, anchors::left);
            REQUIRE(it->x == 1000);

            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->x == 1025);

            it->anchors.set_left(it50, anchors::right);
            REQUIRE(it->x == 1050);
        }

        SECTION("horizontal center")
        {
            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;
            it->width = 10;

            it->anchors.set_horizontal_center(it50, anchors::left);
            REQUIRE(it->x == -5);

            it->anchors.set_horizontal_center(it50, anchors::horizontal_center);
            REQUIRE(it->x == 20);

            it->anchors.set_horizontal_center(it50, anchors::right);
            REQUIRE(it->x == 45);
        }

        SECTION("right")
        {
            it->width = 10;

            it->anchors.set_right(it50, anchors::left);
            REQUIRE(it->x == -10);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->x == 15);

            it->anchors.set_right(it50, anchors::right);
            REQUIRE(it->x == 40);
        }

        SECTION("right with margin")
        {
            it->anchors.left_margin = 1000;
            it->anchors.right_margin = 10000;
            it->width = 10;

            it->anchors.set_right(it50, anchors::left);
            REQUIRE(it->x == -10 - 10000);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->x == 15 - 10000);

            it->anchors.set_right(it50, anchors::right);
            REQUIRE(it->x == 40 - 10000);
        }

        SECTION("dynamic change")
        {
            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->x == 25);

            it50->width = 1000;
            REQUIRE(it->x == 500);

            property<unit> some = 1000;
            it50->width = BIND_EQ(some);
            REQUIRE(it->x == 500);

            some = 2000;
            REQUIRE(it->x == 1000);
        }

        SECTION("size set after anchor")
        {
            it->anchors.set_right(it50, anchors::right);
            it->width = 10;
            REQUIRE(it->x == 40);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->x == 15);

            it->anchors.clear();
            it->anchors.set_horizontal_center(it50, anchors::horizontal_center);
            REQUIRE(it->x == 20);
        }
    }

    SECTION("calculate width")
    {
        SECTION("no horizontal")
        {
            it->width = 1000;
            REQUIRE(it->width == 1000);
        }

        SECTION("left")
        {
            it->width = 1000;
            it->anchors.set_left(it50, anchors::left);
            REQUIRE(it->width == 1000);
        }

        SECTION("horizontal center")
        {
            it->width = 1000;
            it->anchors.set_horizontal_center(it50, anchors::left);
            REQUIRE(it->width == 1000);
        }

        SECTION("right")
        {
            it->width = 1000;
            it->anchors.set_right(it50, anchors::left);
            REQUIRE(it->width == 1000);
        }

        SECTION("left & right")
        {
            it->width = 1000;
            it->anchors.set_left(it50, anchors::left);
            it->anchors.set_right(it50, anchors::left);
            REQUIRE(it->width == 0);

            it->anchors.set_right(it50, anchors::horizontal_center);
            REQUIRE(it->width == 25);

            it->anchors.set_right(it50, anchors::right);
            REQUIRE(it->width == 50);

            it->anchors.set_left(it50, anchors::horizontal_center);
            REQUIRE(it->width == 25);

            it->anchors.set_left(it50, anchors::right);
            REQUIRE(it->width == 0);
        }

        SECTION("dynamic change")
        {
            it->anchors.set_left(it50, anchors::left);
            it->anchors.set_right(it50, anchors::right);
            REQUIRE(it->width == 50);

            it50->width = 1000;
            REQUIRE(it->width == 1000);

            property<unit> some = 1000;
            it50->width = BIND_EQ(some);
            REQUIRE(it->width == 1000);

            some = 2000;
            REQUIRE(it->width == 2000);
        }
    }

    SECTION("calculate y: as sibling")
    {
        SECTION("no vertical")
        {
            it->y = 1000;
            REQUIRE(it->y == 1000);

            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;
            REQUIRE(it->y == 1000);
        }

        SECTION("left")
        {
            it->anchors.set_top(it50, anchors::top);
            REQUIRE(it->y == 50);

            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->y == 75);

            it->anchors.set_top(it50, anchors::bottom);
            REQUIRE(it->y == 100);
        }

        SECTION("left with margin")
        {
            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;

            it->anchors.set_top(it50, anchors::top);
            REQUIRE(it->y == 1050);

            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->y == 1075);

            it->anchors.set_top(it50, anchors::bottom);
            REQUIRE(it->y == 1100);
        }

        SECTION("horizontal center")
        {
            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;
            it->height = 10;

            it->anchors.set_vertical_center(it50, anchors::top);
            REQUIRE(it->y == 45);

            it->anchors.set_vertical_center(it50, anchors::vertical_center);
            REQUIRE(it->y == 70);

            it->anchors.set_vertical_center(it50, anchors::bottom);
            REQUIRE(it->y == 95);
        }

        SECTION("right")
        {
            it->height = 10;

            it->anchors.set_bottom(it50, anchors::top);
            REQUIRE(it->y == 40);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->y == 65);

            it->anchors.set_bottom(it50, anchors::bottom);
            REQUIRE(it->y == 90);
        }

        SECTION("right with margin")
        {
            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;
            it->height = 10;

            it->anchors.set_bottom(it50, anchors::top);
            REQUIRE(it->y == 40 - 10000);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->y == 65 - 10000);

            it->anchors.set_bottom(it50, anchors::bottom);
            REQUIRE(it->y == 90 - 10000);
        }

        SECTION("dynamic change")
        {
            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->y == 75);

            it50->height = 1000;
            REQUIRE(it->y == 550);

            property<unit> some = 1000;
            it50->height = BIND_EQ(some);
            REQUIRE(it->y == 550);

            some = 2000;
            REQUIRE(it->y == 1050);
        }

        SECTION("size set after anchor")
        {
            it->anchors.set_bottom(it50, anchors::bottom);
            it->height = 10;
            REQUIRE(it->y == 90);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->y == 65);

            it->anchors.clear();
            it->anchors.set_vertical_center(it50, anchors::vertical_center);
            REQUIRE(it->y == 70);
        }
    }

    SECTION("calculate y: as child")
    {
        it->parent = it50;

        SECTION("no vertical")
        {
            it->y = 1000;
            REQUIRE(it->y == 1000);

            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;
            REQUIRE(it->y == 1000);
        }

        SECTION("top")
        {
            it->anchors.set_top(it50, anchors::top);
            REQUIRE(it->y == 0);

            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->y == 25);

            it->anchors.set_top(it50, anchors::bottom);
            REQUIRE(it->y == 50);
        }

        SECTION("top with margin")
        {
            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;

            it->anchors.set_top(it50, anchors::top);
            REQUIRE(it->y == 1000);

            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->y == 1025);

            it->anchors.set_top(it50, anchors::bottom);
            REQUIRE(it->y == 1050);
        }

        SECTION("vertical center")
        {
            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;
            it->height = 10;

            it->anchors.set_vertical_center(it50, anchors::top);
            REQUIRE(it->y == -5);

            it->anchors.set_vertical_center(it50, anchors::vertical_center);
            REQUIRE(it->y == 20);

            it->anchors.set_vertical_center(it50, anchors::bottom);
            REQUIRE(it->y == 45);
        }

        SECTION("bottom")
        {
            it->height = 10;

            it->anchors.set_bottom(it50, anchors::top);
            REQUIRE(it->y == -10);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->y == 15);

            it->anchors.set_bottom(it50, anchors::bottom);
            REQUIRE(it->y == 40);
        }

        SECTION("bottom with margin")
        {
            it->anchors.top_margin = 1000;
            it->anchors.bottom_margin = 10000;
            it->height = 10;

            it->anchors.set_bottom(it50, anchors::top);
            REQUIRE(it->y == -10 - 10000);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->y == 15 - 10000);

            it->anchors.set_bottom(it50, anchors::bottom);
            REQUIRE(it->y == 40 - 10000);
        }

        SECTION("dynamic change")
        {
            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->y == 25);

            it50->height = 1000;
            REQUIRE(it->y == 500);

            property<unit> some = 1000;
            it50->height = BIND_EQ(some);
            REQUIRE(it->y == 500);

            some = 2000;
            REQUIRE(it->y == 1000);
        }

        SECTION("size set after anchor")
        {
            it->anchors.set_bottom(it50, anchors::bottom);
            it->height = 10;
            REQUIRE(it->y == 40);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->y == 15);

            it->anchors.clear();
            it->anchors.set_vertical_center(it50, anchors::vertical_center);
            REQUIRE(it->y == 20);
        }
    }

    SECTION("calculate height")
    {
        SECTION("no vertical")
        {
            it->height = 1000;
            REQUIRE(it->height == 1000);
        }

        SECTION("top")
        {
            it->height = 1000;
            it->anchors.set_top(it50, anchors::top);
            REQUIRE(it->height == 1000);
        }

        SECTION("vertical center")
        {
            it->height = 1000;
            it->anchors.set_vertical_center(it50, anchors::top);
            REQUIRE(it->height == 1000);
        }

        SECTION("bottom")
        {
            it->height = 1000;
            it->anchors.set_bottom(it50, anchors::top);
            REQUIRE(it->height == 1000);
        }

        SECTION("top & bottom")
        {
            it->height = 1000;
            it->anchors.set_top(it50, anchors::top);
            it->anchors.set_bottom(it50, anchors::top);
            REQUIRE(it->height == 0);

            it->anchors.set_bottom(it50, anchors::vertical_center);
            REQUIRE(it->height == 25);

            it->anchors.set_bottom(it50, anchors::bottom);
            REQUIRE(it->height == 50);

            it->anchors.set_top(it50, anchors::vertical_center);
            REQUIRE(it->height == 25);

            it->anchors.set_top(it50, anchors::bottom);
            REQUIRE(it->height == 0);
        }

        SECTION("dynamic change")
        {
            it->anchors.set_top(it50, anchors::top);
            it->anchors.set_bottom(it50, anchors::bottom);
            REQUIRE(it->height == 50);

            it50->height = 1000;
            REQUIRE(it->height == 1000);

            property<unit> some = 1000;
            it50->height = BIND_EQ(some);
            REQUIRE(it->height == 1000);

            some = 2000;
            REQUIRE(it->height == 2000);
        }
    }

    SECTION("propagation: child height tracks parent external height change")
    {
        auto it2 = make_ptr<item>();
        it2->parent = it;

        it->anchors.set_top(it50, anchors::bottom);
        it->height = 100;

        it2->anchors.set_top(it, anchors::top);
        it2->anchors.set_bottom(it, anchors::bottom);
        REQUIRE(it2->height == 100);

        it->height = 200;
        REQUIRE(it2->height == 200);

        it->height = 0;
        REQUIRE(it2->height == 0);
    }

    SECTION("propagation: child width tracks parent external width change")
    {
        auto it2 = make_ptr<item>();
        it2->parent = it;

        it->anchors.set_left(it50, anchors::right);
        it->width = 100;

        it2->anchors.set_left(it, anchors::left);
        it2->anchors.set_right(it, anchors::right);
        REQUIRE(it2->width == 100);

        it->width = 200;
        REQUIRE(it2->width == 200);

        it->width = 0;
        REQUIRE(it2->width == 0);
    }
}

TEST_CASE("destroying an anchored item reached by a live signal chain")
{
    auto root = make_ptr<item>();
    root->width = 100;

    auto victim = make_ptr<item>();
    victim->width = 30;
    root->add(victim);
    victim->anchors.set_right(root, anchors::right);
    REQUIRE(victim->x == 70);

    // children_changed is emitted from before_destroyed, while the dying child
    // is still listed. Resizing root from there sends horizontal_changed back
    // into the anchors of the item that is currently being destroyed.
    root->children_changed.connect([&] { root->width = 500; });

    REQUIRE_NOTHROW(victim.reset());
    REQUIRE(root->width == 500);
}

TEST_CASE("destroying an item anchored to a sibling chain")
{
    auto root = make_ptr<item>();
    root->width = 100;

    auto first = make_ptr<item>();
    first->width = 20;
    auto second = make_ptr<item>();
    second->width = 30;
    root->add(first);
    root->add(second);

    first->anchors.set_right(root, anchors::right);
    second->anchors.set_left(first, anchors::right);

    root->children_changed.connect([&] { root->width = 500; });

    REQUIRE_NOTHROW(second.reset());
}

TEST_CASE("Explicit side margins win over margins in any order")
{
    auto parent = make_ptr<item>();
    parent->width = 100;
    parent->height = 100;
    auto child = parent->add<item>();
    child->anchors.fill(parent);
    child->anchors.left_margin = 20;
    child->anchors.margins = 10;
    child->anchors.bottom_margin = 5;

    REQUIRE(*child->anchors.left_margin == 20);
    REQUIRE(*child->anchors.top_margin == 10);
    REQUIRE(*child->x == 20);
    REQUIRE(*child->y == 10);
    REQUIRE(*child->width == 70);
    REQUIRE(*child->height == 85);

    child->anchors.margins = 4;
    REQUIRE(*child->x == 20);
    REQUIRE(*child->y == 4);
    REQUIRE(*child->width == 76);
    REQUIRE(*child->height == 91);
}

TEST_CASE("Anchors give an item a negative size when its margins overlap")
{
    // Measured with Qt Quick 6.10: anchored sizes are not clamped at zero.
    auto panel = make_ptr<item>();
    panel->width = 30;
    panel->height = 20;
    auto inset = make_ptr<item>();
    inset->parent = panel;
    inset->anchors.fill(panel);
    inset->anchors.margins = 24;
    auto below = make_ptr<item>();
    below->parent = panel;
    below->anchors.set_left(inset, anchors::left);
    below->anchors.set_right(inset, anchors::right);
    below->anchors.set_top(inset, anchors::bottom);

    REQUIRE(*inset->x == 24);
    REQUIRE(*inset->y == 24);
    REQUIRE(*inset->width == -18);
    REQUIRE(*inset->height == -28);
    REQUIRE(*below->y == -4);
    REQUIRE(*below->width == -18);

    auto reference = make_ptr<item>();
    reference->x = 50;
    reference->width = 50;
    auto crossed = make_ptr<item>();
    crossed->anchors.set_left(reference, anchors::right);
    crossed->anchors.set_right(reference, anchors::left);
    REQUIRE(*crossed->x == 100);
    REQUIRE(*crossed->width == -50);
}

TEST_CASE("Anchors put center lines at whole pixel offsets")
{
    // Measured with Qt Quick 6.10: half of each width and height is rounded.
    auto panel = make_ptr<item>();
    panel->width = 101;
    panel->height = 51;
    auto whole = make_ptr<item>();
    whole->parent = panel;
    whole->width = 40;
    whole->height = 20;
    whole->anchors.center_in(panel);
    auto fractional = make_ptr<item>();
    fractional->parent = panel;
    fractional->width = 20.5f;
    fractional->height = 9.5f;
    fractional->anchors.center_in(panel);
    auto sibling = make_ptr<item>();
    sibling->parent = panel;
    sibling->x = 3;
    sibling->y = 2;
    sibling->width = 101;
    sibling->height = 7;
    auto beside = make_ptr<item>();
    beside->parent = panel;
    beside->anchors.set_left(sibling, anchors::horizontal_center);
    beside->anchors.set_top(sibling, anchors::vertical_center);
    auto negative = make_ptr<item>();
    negative->parent = panel;
    negative->width = -5;
    negative->anchors.set_horizontal_center(panel, anchors::horizontal_center);

    REQUIRE(*whole->x == 31);
    REQUIRE(*whole->y == 16);
    REQUIRE(*fractional->x == 41);
    REQUIRE(*fractional->y == 21);
    REQUIRE(*beside->x == 54);
    REQUIRE(*beside->y == 6);
    REQUIRE(*negative->x == 54);

    panel->width = 103;
    REQUIRE(*whole->x == 32);
}

TEST_CASE("An edge and a center anchor stretch an item to twice their distance")
{
    // Measured with Qt Quick 6.10.
    auto panel = make_ptr<item>();
    panel->width = 101;
    panel->height = 51;
    auto sibling = make_ptr<item>();
    sibling->parent = panel;
    sibling->x = 3;
    sibling->y = 2;
    sibling->width = 101;
    sibling->height = 7;
    auto from_left = make_ptr<item>();
    from_left->parent = panel;
    from_left->anchors.left_margin = 2;
    from_left->anchors.set_left(panel, anchors::left);
    from_left->anchors.set_horizontal_center(panel, anchors::horizontal_center);
    auto from_right = make_ptr<item>();
    from_right->parent = panel;
    from_right->anchors.right_margin = 3;
    from_right->anchors.set_right(panel, anchors::right);
    from_right->anchors.set_horizontal_center(panel,
                                              anchors::horizontal_center);
    auto from_top = make_ptr<item>();
    from_top->parent = panel;
    from_top->anchors.set_top(sibling, anchors::top);
    from_top->anchors.set_vertical_center(sibling, anchors::vertical_center);
    auto from_bottom = make_ptr<item>();
    from_bottom->parent = panel;
    from_bottom->anchors.set_bottom(panel, anchors::bottom);
    from_bottom->anchors.set_vertical_center(panel, anchors::vertical_center);

    REQUIRE(*from_left->x == 2);
    REQUIRE(*from_left->width == 98);
    REQUIRE(*from_right->x == 4);
    REQUIRE(*from_right->width == 94);
    REQUIRE(*from_top->y == 2);
    REQUIRE(*from_top->height == 8);
    REQUIRE(*from_bottom->y == 1);
    REQUIRE(*from_bottom->height == 50);

    panel->width = 121;
    REQUIRE(*from_right->x == 4);
    REQUIRE(*from_right->width == 114);
}

TEST_CASE("align_when_centered off keeps the exact half size")
{
    // Measured with Qt Quick 6.10 (anchors.alignWhenCentered).
    auto panel = make_ptr<item>();
    panel->width = 101;
    panel->height = 51;
    auto centered = make_ptr<item>();
    centered->parent = panel;
    centered->width = 7;
    centered->height = 3;
    centered->anchors.align_when_centered = false;
    centered->anchors.center_in(panel);
    auto sibling = make_ptr<item>();
    sibling->parent = panel;
    sibling->x = 3;
    sibling->width = 101;
    auto beside = make_ptr<item>();
    beside->parent = panel;
    beside->anchors.set_left(sibling, anchors::horizontal_center);

    REQUIRE(*centered->x == 47.5f);
    REQUIRE(*centered->y == 24.5f);
    REQUIRE(*beside->x == 54);

    // As in Qt, items anchored to the sibling follow on its next change.
    sibling->anchors.align_when_centered = false;
    REQUIRE(*beside->x == 54);
    sibling->width = 103;
    REQUIRE(*beside->x == 54.5f);
    centered->anchors.align_when_centered = true;
    REQUIRE(*centered->x == 47);
    REQUIRE(*centered->y == 24);
}
