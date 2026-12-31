#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

using namespace circle;

// Measured with Qt Quick 6.10.

namespace {

struct track
{
    int number{};
    std::string group;
};

COMPONENT(item, group_label)
{
    property<std::string> shown;
    BODY(group_label) { obj.height = 10; }
};

struct fixture
{
    runtime host_runtime;
    trackable<vector_model<track>> model;
    trackable<list_view<track>> view;

    explicit fixture(unit cell_size = 0)
    {
        for (int index = 0; index < 20; ++index)
        {
            model->append({index, std::string(1, char('A' + index / 4))});
        }
        view->width = 200;
        view->height = 100;
        view->spacing = 5;
        view->cell_size = cell_size;
        view->set_delegate<item>(
            [](item& it, property<int>&, property<track>& data) {
                it.height = 20;
                it.implicit_width = BIND((data, value), unit(value.number));
            });
        view->set_model(model);
        view->set_section<group_label>(
            &track::group, [](group_label& label, property<std::string>& text) {
                label.shown = BIND_EQ(text);
            });
        view->set_header<item>()->height = 30;
        view->polish_tree();
    }

    // Rows by number and labels by text with their places in the viewport.
    std::map<std::string, unit> shown()
    {
        std::map<std::string, unit> result;
        for (const auto& child : view->children())
        {
            const unit place = *child->y - *view->content_y;
            if (!*child->visible || child == *view->header_item ||
                place >= 100 || place + *child->height <= 0)
            {
                continue;
            }
            auto* label = dynamic_cast<group_label*>(child.get());
            const auto name =
                label
                    ? *label->shown
                    : std::to_string(static_cast<int>(*child->implicit_width));
            result[name] =
                result.count(name) ? std::max(result[name], place) : place;
        }
        return result;
    }
};

using places = std::map<std::string, unit>;

} // namespace

TEST_CASE("list_view labels the first row of each section")
{
    fixture test{GENERATE(unit{0}, unit{20})};
    REQUIRE(test.shown() == places{{"A", 30}, {"0", 40}, {"1", 65}, {"2", 90}});
    REQUIRE(*test.view->current_section == "A");
    REQUIRE(test.view->index_at(5, 35) == -1);
    REQUIRE(test.view->index_at(5, 45) == 0);
    test.view->position_view_at_index(4, list_view_base::beginning);
    REQUIRE(test.shown() ==
            places{{"B", 0}, {"4", 10}, {"5", 35}, {"6", 60}, {"7", 85}});
    REQUIRE(*test.view->current_section == "B");
    test.view->position_view_at_index(5, list_view_base::beginning);
    REQUIRE(test.shown() ==
            places{{"5", 0}, {"6", 25}, {"7", 50}, {"C", 75}, {"8", 85}});
    test.view->position_view_at_end();
    test.view->position_view_at_beginning();
    REQUIRE(test.shown().at("A") == 30);
}

TEST_CASE("list_view sections follow model changes")
{
    fixture test;
    test.model->insert(2, {100, "X"});
    REQUIRE(test.shown() == places{{"A", 30}, {"0", 40}, {"1", 65}, {"X", 90}});
    test.model->update(2, [](track& row) { row.group = "A"; });
    REQUIRE(test.shown() ==
            places{{"A", 30}, {"0", 40}, {"1", 65}, {"100", 90}});
    test.model->remove(2);
    test.model->remove(0, 4);
    REQUIRE(test.shown() == places{{"B", 30}, {"4", 40}, {"5", 65}, {"6", 90}});
    REQUIRE(*test.view->current_section == "B");
    test.model->clear();
    REQUIRE(test.shown().empty());
    REQUIRE(test.view->current_section->empty());
}

TEST_CASE("list_view keeps the current label at the start")
{
    fixture test;
    test.model->remove(0, 4);
    test.view->current_label_at_start = true;
    REQUIRE(test.shown().at("B") == 30);
    test.view->content_y = 60;
    REQUIRE(test.shown().at("B") == 0);
    REQUIRE(test.shown().at("5") == 5);
    REQUIRE(test.shown().at("C") == 80);
    // The next label pushes it out.
    test.view->content_y = 134;
    REQUIRE(test.shown().at("C") == 6);
    REQUIRE(test.shown().at("B") == -4);
    test.view->content_y = 141;
    REQUIRE(test.shown().at("C") == 0);
    REQUIRE(*test.view->current_section == "C");

    // It does not cover the row the view moves to.
    test.view->position_view_at_index(6, list_view_base::beginning);
    REQUIRE(test.shown().at("10") == 10);
    test.view->position_view_at_index(8, list_view_base::beginning);
    REQUIRE(test.shown().at("D") == 0);
    REQUIRE(test.shown().at("12") == 10);
}

TEST_CASE("list_view highlight leaves out the section label")
{
    fixture test;
    auto highlight = test.view->set_highlight<item>();
    test.view->highlight_move_duration = 0;
    test.view->current_index = 4;
    REQUIRE(*highlight->height == 20);
    REQUIRE(*highlight->y == *(*test.view->current_item)->y);
    test.view->clear_section();
    REQUIRE(*test.view->current_section == "");
    REQUIRE(*highlight->y == *(*test.view->current_item)->y);
    test.view->polish_tree();
    for (const auto& child : test.view->children())
    {
        REQUIRE_FALSE(dynamic_cast<group_label*>(child.get()));
    }
}
