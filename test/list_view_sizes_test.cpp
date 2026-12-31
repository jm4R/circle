#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

// The positions in the viewport were measured with Qt Quick 6.10. Qt moves the
// origin of the content instead of its position, so only those are compared.

namespace {

struct sized_row
{
    int number{};
    unit size{};
};

struct fixture
{
    runtime host_runtime;
    trackable<vector_model<sized_row>> model;
    trackable<list_view<sized_row>> view;

    explicit fixture(
        list_view_base::orientation_t direction = list_view_base::vertical)
    {
        for (int index = 0; index < 100; ++index)
        {
            model->append({index, unit{20} + (index % 5) * 10});
        }
        view->orientation = direction;
        view->width = direction == list_view_base::vertical ? 200 : 100;
        view->height = direction == list_view_base::vertical ? 100 : 200;
        view->set_delegate<item>(
            [direction](item& it, property<int>&, property<sized_row>& data) {
                (direction == list_view_base::vertical ? it.height : it.width) =
                    BIND((data, value), value.size);
                it.implicit_width = BIND((data, value), unit(value.number));
            });
        view->set_model(model);
        settle();
    }

    bool vertical() const
    {
        return *view->orientation == list_view_base::vertical;
    }
    property<unit>& position()
    {
        return vertical() ? view->content_y : view->content_x;
    }
    void settle() { view->polish_tree(); }

    // Number of each visible row and its place in the viewport.
    std::map<int, unit> shown()
    {
        std::map<int, unit> result;
        for (const auto& child : view->children())
        {
            if (child && *child->visible)
            {
                result[static_cast<int>(*child->implicit_width)] =
                    (vertical() ? *child->y : *child->x) - *position();
            }
        }
        return result;
    }
    item_ptr shown_row(int number)
    {
        for (const auto& child : view->children())
        {
            if (child && *child->visible && *child->implicit_width == number)
            {
                return child;
            }
        }
        return {};
    }
};

using rows = std::map<int, unit>;

} // namespace

TEST_CASE("rows take the sizes of their delegates")
{
    const auto direction =
        GENERATE(list_view_base::vertical, list_view_base::horizontal);
    fixture test{direction};
    REQUIRE(test.shown() == rows{{0, 0}, {1, 20}, {2, 50}, {3, 90}});
    // The average of the rows shown so far stands for the others.
    REQUIRE((test.vertical() ? *test.view->content_height
                             : *test.view->content_width) == 3500);
    for (int step = 0; step < 100; ++step)
    {
        const unit extent = test.vertical() ? *test.view->content_height
                                            : *test.view->content_width;
        test.position() = std::min(*test.position() + 40, extent - 100);
    }
    REQUIRE((test.vertical() ? *test.view->content_height
                             : *test.view->content_width) == 4000);
    REQUIRE(*test.position() == 3900);
    REQUIRE(test.shown() == rows{{98, -10}, {99, 40}});
}

TEST_CASE("rows measured before the visible ones do not move them")
{
    fixture test;
    test.view->position_view_at_end();
    REQUIRE(test.shown() == rows{{98, -10}, {99, 40}});
    for (const int step : {5, 6, 20, 30, 40})
    {
        const auto before = test.shown();
        test.position() = *test.position() - step;
        const auto after = test.shown();
        for (const auto& [number, place] : before)
        {
            if (after.count(number))
            {
                REQUIRE(after.at(number) == Approx(place + step));
            }
        }
    }
    for (int step = 0; step < 300 && *test.position() > 0; ++step)
    {
        test.position() = std::max(unit{0}, *test.position() - 37);
    }
    REQUIRE(*test.position() == 0);
    REQUIRE(test.shown() == rows{{0, 0}, {1, 20}, {2, 50}, {3, 90}});
    REQUIRE(*test.view->content_height == 4000);
}

TEST_CASE("position_view_at_index reaches rows that were not measured")
{
    fixture test;
    test.view->position_view_at_index(50, list_view_base::center);
    REQUIRE(test.shown().at(50) == Approx(40));
    test.view->position_view_at_index(20, list_view_base::end);
    REQUIRE(test.shown().at(20) == Approx(80));
    test.view->position_view_at_index(73, list_view_base::beginning);
    REQUIRE(test.shown().at(73) == Approx(0).margin(0.01));
    test.view->current_index = 90;
    REQUIRE(test.shown().at(90) == Approx(80));
    test.view->current_index = 30;
    REQUIRE(test.shown().at(30) == Approx(0).margin(0.01));
}

TEST_CASE("changes before the visible rows leave them in place")
{
    const bool fixed = GENERATE(false, true);
    fixture test;
    test.view->cell_size = fixed ? 35 : 0;
    test.position() = 505;
    const auto before = test.shown();
    test.model->insert(0, {1000, 70});
    REQUIRE(test.shown() == before);
    test.model->remove(0, 2);
    REQUIRE(test.shown() == before);

    // An insertion at the first visible row takes its place.
    const int first = test.view->index_at(0, *test.position());
    const auto place = before.begin()->second;
    test.model->insert(static_cast<std::size_t>(first), {1001, 70});
    REQUIRE(test.shown().at(1001) == Approx(place));
    REQUIRE(test.shown().at(before.begin()->first) ==
            Approx(place + (fixed ? 35 : 70)));
}

TEST_CASE("a row inserted at the top of the list becomes visible")
{
    fixture test;
    test.model->insert(0, {1000, 70});
    REQUIRE(test.shown() == rows{{1000, 0}, {0, 70}, {1, 90}});
    test.model->remove(0);
    REQUIRE(test.shown() == rows{{0, 0}, {1, 20}, {2, 50}, {3, 90}});
}

TEST_CASE("a row that changes its size moves the following ones")
{
    fixture test;
    test.shown_row(1)->height = 60;
    test.settle();
    REQUIRE(test.shown() == rows{{0, 0}, {1, 20}, {2, 80}});

    // Role data may change the size as well; the cut row keeps its top.
    test.position() = 5;
    test.model->set(0, {0, 50});
    test.settle();
    REQUIRE(test.shown() == rows{{0, -5}, {1, 45}});
}

TEST_CASE("spacing separates rows")
{
    fixture test;
    test.view->spacing = 10;
    REQUIRE(test.shown() == rows{{0, 0}, {1, 30}, {2, 70}});
    REQUIRE(test.view->index_at(5, 19) == 0);
    REQUIRE(test.view->index_at(5, 25) == -1);
    REQUIRE(test.view->index_at(5, 30) == 1);
    test.position() = 25;
    REQUIRE(test.shown().count(0) == 0);
    test.view->cell_size = 40;
    REQUIRE(*test.view->content_height == 100 * 50 - 10);
    test.view->position_view_at_end();
    REQUIRE(test.shown().at(99) == 60);
}

TEST_CASE("wrapped text sets the height of its row")
{
    runtime host_runtime;
    scene host{host_runtime, 300, 300};
    trackable<vector_model<std::string>> model{
        {"short", "a rather long text that needs more than one line here",
         "short"}};
    auto view = host.content_item()->add<list_view<std::string>>();
    view->width = 120;
    view->height = 300;
    view->set_delegate<text>(
        [](text& it, property<int>&, property<std::string>& data) {
            it.wrap_mode = text::word_wrap;
            it.text = BIND_EQ(data);
        });
    view->set_model(model);
    const auto height_of = [&](int index) {
        view->current_index = index;
        return *(*view->current_item)->height;
    };
    const unit line = height_of(0);
    const unit narrow = height_of(1);
    REQUIRE(narrow >= 2 * line);
    REQUIRE(*view->content_height == Approx(2 * line + narrow));
    view->width = 1000;
    REQUIRE(height_of(1) == line);
    REQUIRE(*view->content_height == Approx(3 * line));
}

TEST_CASE("delegates laid out by a column size their rows")
{
    runtime host_runtime;
    scene host{host_runtime, 300, 300};
    trackable<vector_model<int>> model{{1, 3, 2}};
    auto view = host.content_item()->add<list_view<int>>();
    view->width = 100;
    view->height = 300;
    view->set_delegate<column>(
        [](column& it, property<int>&, property<int>& data) {
            auto lines = it.add<rectangle>();
            lines->width = 10;
            lines->height = BIND((data, count), count * unit{10});
            auto footer = it.add<rectangle>();
            footer->width = 10;
            footer->height = 5;
        });
    view->set_model(model);
    REQUIRE(*view->content_height == 75);
    model->set(1, 6);
    view->polish_tree();
    REQUIRE(*view->content_height == 105);
}

TEST_CASE("a flick continues over rows measured on the way")
{
    fixture test;
    test.view->position_view_at_index(50, list_view_base::beginning);
    test.view->flick(0, 1500);
    int steps{};
    while (*test.view->flicking && ++steps < 200)
    {
        const auto before = test.shown();
        test.host_runtime.advance(16ms);
        const auto after = test.shown();
        for (const auto& [number, place] : before)
        {
            if (after.count(number))
            {
                // Rows only move down, by at most the speed of the flick.
                REQUIRE(after.at(number) >= place - 0.01f);
                REQUIRE(after.at(number) - place < 1500 * 0.017f + 1);
            }
        }
    }
    REQUIRE(steps > 10);
    REQUIRE(*test.view->flicking == false);
}

TEST_CASE("a replaced model shows its current row")
{
    fixture test;
    trackable<vector_model<sized_row>> other;
    for (int index = 0; index < 50; ++index)
    {
        other->append({index, index < 10 ? unit{90} : unit{30}});
    }
    trackable<list_view<sized_row>> view;
    view->width = 200;
    view->height = 100;
    view->current_index = 40;
    view->set_delegate<item>(
        [](item& it, property<int>&, property<sized_row>& data) {
            it.height = BIND((data, value), value.size);
        });
    view->set_model(other);
    REQUIRE(*view->current_index == 40);
    REQUIRE(*view->current_item);
    REQUIRE(*(*view->current_item)->y - *view->content_y == Approx(70));
}

TEST_CASE("rows without a size are all shown")
{
    trackable<vector_model<int>> model{{1, 2, 3}};
    trackable<list_view<int>> view;
    view->width = view->height = 100;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    REQUIRE(view->children().size() == 3);
    model->append(4);
    REQUIRE(view->children().size() == 4);
    REQUIRE(*view->current_item);
}
