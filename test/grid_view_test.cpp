#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <chrono>
#include <map>
#include <utility>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

// Measured with Qt Quick 6.10.

namespace {

using place = std::pair<unit, unit>;
using places = std::map<int, place>;

struct fixture
{
    runtime host_runtime;
    scene host{host_runtime, 400, 400};
    trackable<vector_model<int>> model;
    tracking_ptr<grid_view<int>> view{
        host.content_item()->add<grid_view<int>>()};

    fixture()
    {
        for (int index = 0; index < 23; ++index)
        {
            model->append(index);
        }
        view->width = 250;
        view->height = 100;
        view->cell_width = 70;
        view->cell_height = 40;
        view->set_delegate<item>(
            [](item& it, property<int>&, property<int>& data) {
                it.width = it.height = 10;
                it.implicit_width = BIND((data, value), unit(value));
            });
        view->set_model(model);
    }

    places shown()
    {
        places result;
        for (const auto& child : view->children())
        {
            const place at{*child->x - *view->content_x,
                           *child->y - *view->content_y};
            if (*child->visible && child != *view->header_item &&
                child != *view->footer_item && child != *view->highlight_item &&
                at.first < 250 && at.second < 100 && at.first > -70 &&
                at.second > -40)
            {
                REQUIRE(*child->width == 10);
                result[static_cast<int>(*child->implicit_width)] = at;
            }
        }
        return result;
    }
};

} // namespace

TEST_CASE("grid_view has the defaults of GridView")
{
    grid_view<int> view;
    REQUIRE(*view.cell_width == 100);
    REQUIRE(*view.cell_height == 100);
    REQUIRE(*view.current_index == -1);
}

TEST_CASE("grid_view fills lines from left to right")
{
    fixture test;
    REQUIRE(*test.view->content_height == 320);
    REQUIRE(*test.view->content_width == 0);
    REQUIRE(test.shown() == places{{0, {0, 0}},
                                   {1, {70, 0}},
                                   {2, {140, 0}},
                                   {3, {0, 40}},
                                   {4, {70, 40}},
                                   {5, {140, 40}},
                                   {6, {0, 80}},
                                   {7, {70, 80}},
                                   {8, {140, 80}}});
    REQUIRE(test.view->index_at(75, 1) == 1);
    REQUIRE(test.view->index_at(215, 1) == -1);
    REQUIRE(test.view->index_at(75, 41) == 4);

    test.view->width = 150;
    REQUIRE(*test.view->content_height == 480);
    REQUIRE(test.shown().at(2) == place{0, 40});
    test.view->width = 50;
    REQUIRE(*test.view->content_height == 920);
    REQUIRE(test.shown() == places{{0, {0, 0}}, {1, {0, 40}}, {2, {0, 80}}});
}

TEST_CASE("grid_view fills lines from top to bottom")
{
    fixture test;
    test.view->flow = grid_view_base::flow_top_to_bottom;
    REQUIRE(*test.view->content_width == 840);
    REQUIRE(*test.view->content_height == 0);
    REQUIRE(test.shown() == places{{0, {0, 0}},
                                   {1, {0, 40}},
                                   {2, {70, 0}},
                                   {3, {70, 40}},
                                   {4, {140, 0}},
                                   {5, {140, 40}},
                                   {6, {210, 0}},
                                   {7, {210, 40}}});
    test.view->move_current_index_right();
    REQUIRE(*test.view->current_index == 2);
    test.view->move_current_index_down();
    REQUIRE(*test.view->current_index == 3);
}

TEST_CASE("grid_view positions lines with a header and a footer")
{
    fixture test;
    test.view->set_header<item>()->height = 15;
    test.view->set_footer<item>()->height = 25;
    test.view->polish_tree();
    REQUIRE(*test.view->content_height == 360);
    REQUIRE(test.shown().at(4) == place{70, 55});
    test.view->position_view_at_index(10, grid_view_base::beginning);
    REQUIRE(*test.view->content_y == 135);
    REQUIRE(test.shown().at(10) == place{70, 0});
    test.view->position_view_at_index(10, grid_view_base::center);
    REQUIRE(*test.view->content_y == 105);
    test.view->position_view_at_end();
    REQUIRE(*test.view->content_y == 260);
    REQUIRE(test.shown().at(22) == place{70, 35});
    test.view->position_view_at_beginning();
    REQUIRE(*test.view->content_y == 0);
}

TEST_CASE("grid_view moves the current index by cells and lines")
{
    fixture test;
    auto& view = *test.view;
    const auto after = [&](int from, void (grid_view_base::*step)()) {
        view.current_index = from;
        (view.*step)();
        return *view.current_index;
    };
    using base = grid_view_base;
    REQUIRE(after(4, &base::move_current_index_right) == 5);
    REQUIRE(after(5, &base::move_current_index_down) == 8);
    REQUIRE(after(8, &base::move_current_index_left) == 7);
    REQUIRE(after(7, &base::move_current_index_up) == 4);
    REQUIRE(after(1, &base::move_current_index_up) == 1);
    REQUIRE(after(21, &base::move_current_index_down) == 21);
    REQUIRE(after(18, &base::move_current_index_down) == 21);
    REQUIRE(after(20, &base::move_current_index_down) == 20);
    REQUIRE(after(22, &base::move_current_index_right) == 22);
    view.key_navigation_wraps = true;
    REQUIRE(after(22, &base::move_current_index_right) == 0);
    REQUIRE(after(0, &base::move_current_index_left) == 22);
    REQUIRE(after(22, &base::move_current_index_down) == 0);
    REQUIRE(after(1, &base::move_current_index_up) == 22);
    // The current row is scrolled into view.
    REQUIRE(*view.content_y == 220);

    view.current_index = 4;
    view.force_active_focus();
    key_event key{key_code::down};
    test.host.send_key_event(key);
    REQUIRE(key.accepted);
    REQUIRE(*view.current_index == 7);
}

TEST_CASE("grid_view follows model changes")
{
    fixture test;
    test.view->current_index = 4;
    const auto current = *test.view->current_item;
    test.model->insert(0, 100);
    REQUIRE(test.shown().at(100) == place{0, 0});
    REQUIRE(test.shown().at(4) == place{140, 40});
    REQUIRE(*test.view->current_index == 5);
    REQUIRE(*test.view->current_item == current);
    test.model->remove(0, 2);
    REQUIRE(test.shown().at(1) == place{0, 0});
    REQUIRE(test.shown().at(4) == place{0, 40});
    test.model->move(0, 4);
    REQUIRE(test.shown().at(1) == place{70, 40});
    REQUIRE(*test.view->count == 22);
    test.model->clear();
    REQUIRE(*test.view->content_height == 0);
    REQUIRE(test.shown().empty());
}

TEST_CASE("grid_view animates cells to another line")
{
    fixture test;
    auto glide = make_ptr<transition>();
    glide->animate(&item::x, {}, {}, 100);
    glide->animate(&item::y, {}, {}, 100);
    test.view->displaced = glide;
    test.model->insert(0, 100);
    test.host_runtime.advance(50ms);
    REQUIRE(test.shown().at(2).first == Approx(70));
    REQUIRE(test.shown().at(2).second == Approx(20));
    test.host_runtime.advance(60ms);
    REQUIRE(test.shown().at(2) == place{0, 40});
}

TEST_CASE("grid_view highlights the whole cell")
{
    fixture test;
    auto highlight = test.view->set_highlight<item>();
    test.view->highlight_move_duration = 100;
    test.host_runtime.advance(200ms);
    test.view->current_index = 4;
    test.host_runtime.advance(50ms);
    REQUIRE(*highlight->x == Approx(35));
    REQUIRE(*highlight->y == Approx(20));
    test.host_runtime.advance(60ms);
    REQUIRE(*highlight->x == 70);
    REQUIRE(*highlight->y == 40);
    REQUIRE(*highlight->width == 70);
    REQUIRE(*highlight->height == 40);
}
