#include <catch2/catch.hpp>

#include <circle/detail/axis_bounds.hpp>
#include <circle/item.hpp>

#include <algorithm>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>

using namespace circle;

namespace {

struct container : item
{
    using item::detach_child;
};

struct expected_bounds
{
    rect all;
    unit visible_width{}, visible_height{};
};

expected_bounds measure(const item& parent)
{
    expected_bounds result;
    unit left{}, top{}, right{}, bottom{};
    bool first = true;
    for (const auto& child : parent.children())
    {
        if (!child)
        {
            continue;
        }
        const unit end_x = *child->x + *child->width;
        const unit end_y = *child->y + *child->height;
        left = first ? *child->x : std::min(left, *child->x);
        top = first ? *child->y : std::min(top, *child->y);
        right = first ? end_x : std::max(right, end_x);
        bottom = first ? end_y : std::max(bottom, end_y);
        first = false;
        if (*child->visible)
        {
            result.visible_width = std::max(result.visible_width, end_x);
            result.visible_height = std::max(result.visible_height, end_y);
        }
    }
    result.all = {left, top, right - left, bottom - top};
    return result;
}

void check_bounds(const item& parent)
{
    const auto expected = measure(parent);
    REQUIRE(*parent.children_rect == expected.all);
    REQUIRE(*parent.children_width == expected.visible_width);
    REQUIRE(*parent.children_height == expected.visible_height);
}

ptr<item> make_box(unit x, unit y, unit width, unit height)
{
    auto box = make_ptr<item>();
    box->x = x;
    box->y = y;
    box->width = width;
    box->height = height;
    return box;
}

} // namespace

TEST_CASE("Axis bounds need a rebuild only when an edge loses its last child")
{
    detail::axis_bounds bounds;
    bounds.add({0, 50, true});
    bounds.add({0, 50, true});
    bounds.add({10, 80, false});
    CHECK(bounds.start() == 0);
    CHECK(bounds.length() == 80);
    CHECK(bounds.visible_end() == 50);

    CHECK(bounds.remove({0, 50, true}));
    CHECK(bounds.length() == 80);
    CHECK_FALSE(bounds.remove({10, 80, false}));
}

TEST_CASE("Children bounds match a full measurement after random changes")
{
    std::mt19937 random{20261227};
    const auto pick = [&](int low, int high) {
        return std::uniform_int_distribution{low, high}(random);
    };
    // A narrow range makes several children share an edge.
    const auto position = [&] { return unit(pick(-3, 6)); };
    const auto length = [&] { return unit(pick(0, 4)); };

    auto first = make_ptr<container>();
    auto second = make_ptr<container>();
    std::vector<ptr<item>> boxes;
    for (int step = 0; step < 5000; ++step)
    {
        const int action = boxes.empty() ? 0 : pick(0, 11);
        const auto index =
            boxes.empty() ? 0 : std::size_t(pick(0, int(boxes.size()) - 1));
        auto& parent = pick(0, 1) ? *first : *second;
        if (action == 0)
        {
            if (boxes.size() < 12)
            {
                boxes.push_back(
                    make_box(position(), position(), length(), length()));
                parent.add(boxes.back());
            }
        }
        else if (action == 1)
        {
            boxes.erase(boxes.begin() + std::ptrdiff_t(index));
        }
        else if (action == 2)
        {
            parent.add(boxes[index]);
        }
        else if (action == 3)
        {
            parent.detach_child(boxes[index]);
        }
        else if (action == 4)
        {
            boxes[index]->visible = !*boxes[index]->visible;
        }
        else if (action <= 6)
        {
            boxes[index]->x = position();
        }
        else if (action <= 8)
        {
            boxes[index]->y = position();
        }
        else if (action <= 10)
        {
            boxes[index]->width = length();
        }
        else
        {
            boxes[index]->height = length();
        }
        CAPTURE(step, action);
        check_bounds(*first);
        check_bounds(*second);
    }
}

TEST_CASE("Children bounds stay correct when a handler moves a sibling")
{
    auto parent = make_ptr<item>();
    auto a = make_box(0, 0, 10, 10);
    auto b = make_box(5, 5, 10, 10);
    parent->add(a);
    parent->add(b);
    // Runs between the publication of the width and of the whole rectangle.
    scoped_connection moving =
        parent->children_width.value_changed().connect([&] {
            a->x = -*parent->children_width;
            a->height = *parent->children_width;
        });
    b->width = 40;
    CHECK(*parent->children_width == 45);
    check_bounds(*parent);
    b->width = 20;
    check_bounds(*parent);
    // Without b, moving a changes the width it is derived from forever.
    moving.disconnect();
}

TEST_CASE("Children bounds survive a sibling moving while a child is dying")
{
    auto parent = make_ptr<item>();
    auto dying = make_box(0, 0, 0, 0);
    auto sibling = make_box(-5, -5, 3, 3);
    // Connected first, so it runs before the parent stops counting the child.
    dying.before_destroyed() += [&] { sibling.reset(); };
    parent->add(dying);
    parent->add(sibling);
    dying.reset();
    check_bounds(*parent);

    auto next = make_box(20, 30, 5, 5);
    parent->add(next);
    CHECK(*parent->children_rect == rect{20, 30, 5, 5});
    next->x = 40;
    CHECK(*parent->children_rect == rect{40, 30, 5, 5});
}

TEST_CASE("Children bounds forget a child whose constructor failed")
{
    struct failing : item
    {
        explicit failing(item& parent)
        {
            width = 500;
            height = 500;
            parent.add(tracking_from(static_cast<item*>(this)));
            throw std::runtime_error{"construction failed"};
        }
    };
    auto parent = make_ptr<item>();
    auto box = make_box(1, 2, 3, 4);
    parent->add(box);
    CHECK_THROWS_AS(make_ptr<failing>(*parent), std::runtime_error);
    box->width = 6;
    CHECK(*parent->children_rect == rect{1, 2, 6, 4});
    CHECK(*parent->children_width == 7);
}

TEST_CASE("Children bounds recover after a child had an undefined size")
{
    auto parent = make_ptr<item>();
    auto a = make_box(0, 0, 10, 10);
    auto b = make_box(5, 5, 10, 10);
    parent->add(a);
    parent->add(b);
    a->width = std::numeric_limits<unit>::quiet_NaN();
    b->width = 20;
    a->width = 10;
    check_bounds(*parent);
    CHECK(*parent->children_width == 25);
}
