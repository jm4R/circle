#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <map>
#include <vector>

using namespace circle;

namespace {

struct fixture
{
    runtime host_runtime;
    trackable<vector_model<int>> model;
    trackable<list_view<int>> view;
    tracking_ptr<item> header;
    tracking_ptr<item> footer;

    explicit fixture(unit cell_size = 0)
    {
        for (int index = 0; index < 20; ++index)
        {
            model->append(index);
        }
        view->width = 200;
        view->height = 100;
        view->spacing = 5;
        view->cell_size = cell_size;
        view->set_delegate<item>(
            [](item& it, property<int>&, property<int>& data) {
                it.height = 20;
                it.implicit_width = BIND((data, value), unit(value));
            });
        view->set_model(model);
        header = view->set_header<item>();
        header->height = 30;
        footer = view->set_footer<item>();
        footer->height = 40;
        view->polish_tree();
    }

    unit place(const item& value) { return *value.y - *view->content_y; }
    // Places of the rows, of the header (-1) and of the footer (-2).
    std::map<int, unit> shown()
    {
        std::map<int, unit> result;
        const auto keep = [&](int key, const item& value) {
            if (place(value) < 100 && place(value) + *value.height > 0)
            {
                result[key] = place(value);
            }
        };
        for (const auto& child : view->children())
        {
            if (child && *child->visible && child != header && child != footer)
            {
                keep(static_cast<int>(*child->implicit_width), *child);
            }
        }
        keep(-1, *header);
        keep(-2, *footer);
        return result;
    }
};

using places = std::map<int, unit>;

} // namespace

TEST_CASE("list_view scrolls a header and a footer with its rows")
{
    // Measured with Qt Quick 6.10.
    fixture test{GENERATE(unit{0}, unit{20})};
    REQUIRE(*test.view->content_height == 565);
    REQUIRE(test.shown() == places{{-1, 0}, {0, 30}, {1, 55}, {2, 80}});
    REQUIRE(*test.header->width == 200);
    test.view->position_view_at_index(0, list_view_base::beginning);
    REQUIRE(test.shown() == places{{0, 0}, {1, 25}, {2, 50}, {3, 75}});
    test.view->position_view_at_beginning();
    REQUIRE(test.shown().at(-1) == 0);
    test.view->position_view_at_end();
    REQUIRE(test.shown() == places{{17, -10}, {18, 15}, {19, 40}, {-2, 60}});
    test.view->position_view_at_index(19, list_view_base::end);
    REQUIRE(test.shown() == places{{16, 5}, {17, 30}, {18, 55}, {19, 80}});

    const auto before = test.shown();
    test.header->height = 50;
    test.view->polish_tree();
    REQUIRE(test.shown() == before);
    REQUIRE(*test.view->content_height == 585);
    test.view->position_view_at_beginning();
    REQUIRE(test.shown().at(0) == 50);
    REQUIRE(test.view->index_at(5, 5) == -1);
    REQUIRE(test.view->index_at(5, 55) == 0);
}

TEST_CASE("list_view keeps a resized header in view at the top")
{
    fixture test;
    test.header->height = 60;
    test.view->polish_tree();
    REQUIRE(*test.view->content_y == 0);
    REQUIRE(test.shown() == places{{-1, 0}, {0, 60}, {1, 85}});
}

TEST_CASE("list_view shows header and footer without rows")
{
    fixture test;
    test.model->clear();
    REQUIRE(*test.view->content_height == 70);
    REQUIRE(test.shown() == places{{-1, 0}, {-2, 30}});
    test.model->append(7);
    REQUIRE(test.shown() == places{{-1, 0}, {7, 30}, {-2, 50}});
    test.view->clear_header();
    REQUIRE_FALSE(*test.view->header_item);
    REQUIRE_FALSE(test.header);
    REQUIRE(*test.view->content_height == 60);
    auto other = test.view->set_footer<item>();
    REQUIRE_FALSE(test.footer);
    REQUIRE(*test.view->footer_item == item_ptr{other});
    REQUIRE(*test.view->content_height == 20);
}

TEST_CASE("list_view places header and footer along the other axis")
{
    fixture test;
    test.header->width = 25;
    test.footer->width = 35;
    test.view->cell_size = 20;
    test.view->orientation = list_view_base::horizontal;
    test.view->polish_tree();
    REQUIRE(*test.header->x == 0);
    REQUIRE(*test.header->height == 100);
    REQUIRE(*test.view->content_width ==
            *test.header->width + 495 + *test.footer->width);
    REQUIRE(*test.footer->x == *test.header->width + 495);
}

TEST_CASE("list_view takes the height of a wrapped header")
{
    runtime host_runtime;
    scene host{host_runtime, 200, 200};
    trackable<vector_model<int>> model{std::vector<int>{1, 2}};
    auto view = host.content_item()->add<list_view<int>>();
    view->height = 200;
    view->cell_size = 20;
    view->set_delegate<item>([](item&, property<int>&, property<int>&) {});
    view->set_model(model);
    auto title = view->set_header<text>();
    title->wrap_mode = text::word_wrap;
    title->text = "a long title that takes several lines";
    view->width = 500;
    view->polish_tree();
    const unit line = *title->height;
    REQUIRE(*view->content_height == 40 + line);
    view->width = 60;
    view->polish_tree();
    REQUIRE(*title->height >= 2 * line);
    REQUIRE(*view->content_height == 40 + *title->height);
    REQUIRE(*view->content_y == 0);
}
