#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <chrono>
#include <map>
#include <string>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

// Expected values were measured with Qt Quick 6.10.

namespace {

std::vector<int> numbers(int count)
{
    std::vector<int> result;
    for (int index = 0; index < count; ++index)
    {
        result.push_back(index);
    }
    return result;
}

struct list_fixture
{
    runtime host_runtime;
    trackable<vector_model<int>> model{numbers(40)};
    trackable<list_view<int>> view;
    int created{};

    explicit list_fixture(unit cell_size)
    {
        view->width = 200;
        view->height = 100;
        view->cell_size = cell_size;
        view->set_delegate<item>(
            [this](item& it, property<int>& index, property<int>& data) {
                ++created;
                it.height = 20;
                it.implicit_width = BIND((data, value), unit(value));
                it.implicit_height = BIND((index, value), unit(value));
            });
        view->set_model(model);
    }

    // Number of each row in view and its place there.
    std::map<int, unit> shown()
    {
        std::map<int, unit> result;
        for (const auto& child : view->children())
        {
            if (child && *child->visible && *child->y - *view->content_y < 100)
            {
                const int number = static_cast<int>(*child->implicit_width);
                REQUIRE(model->at(static_cast<int>(*child->implicit_height)) ==
                        number);
                result[number] = *child->y - *view->content_y;
            }
        }
        return result;
    }
};

using rows = std::map<int, unit>;

} // namespace

TEST_CASE("vector_model moves rows")
{
    vector_model<int> model{numbers(6)};
    std::vector<int> reported;
    model.rows_moved +=
        [&](int from, int to, int count) { reported = {from, to, count}; };
    model.move(0, 3);
    REQUIRE(model.data() == std::vector{1, 2, 3, 0, 4, 5});
    REQUIRE(reported == std::vector{0, 3, 1});
    model.move(1, 3, 2);
    REQUIRE(model.data() == std::vector{1, 0, 4, 2, 3, 5});
    model.move(3, 0, 2);
    REQUIRE(model.data() == std::vector{2, 3, 1, 0, 4, 5});
    reported.clear();
    model.move(2, 2);
    REQUIRE(reported.empty());
    for (int index = 0; index < 6; ++index)
    {
        vector_model<int> check{numbers(6)};
        check.move(1, 3, 2);
        REQUIRE(check.at(detail::moved_row_index(index, 1, 3, 2)) == index);
    }
}

TEST_CASE("list_view keeps delegates and the current row in a move")
{
    list_fixture test{GENERATE(unit{0}, unit{20})};
    test.view->current_index = 1;
    const int created = test.created;
    const auto row = *test.view->current_item;
    test.model->move(0, 3);
    REQUIRE(test.shown() == rows{{1, 0}, {2, 20}, {3, 40}, {0, 60}, {4, 80}});
    REQUIRE(*test.view->current_index == 0);
    test.model->move(1, 3, 2);
    test.model->move(3, 0, 2);
    REQUIRE(test.shown() == rows{{2, 0}, {3, 20}, {1, 40}, {0, 60}, {4, 80}});
    REQUIRE(*test.view->current_index == 2);
    REQUIRE(*test.view->current_item == row);
    REQUIRE(test.created == created);
    test.model->move(30, 1);
    REQUIRE(test.shown() == rows{{2, 0}, {30, 20}, {3, 40}, {1, 60}, {0, 80}});
}

TEST_CASE("list_view keeps the visible rows when others move before them")
{
    list_fixture test{GENERATE(unit{0}, unit{20})};
    test.view->current_index = 2;
    test.view->content_y = 210;
    const auto before = test.shown();
    test.model->move(0, 30, 2);
    REQUIRE(test.shown() == before);
    REQUIRE(*test.view->content_y == 170);
    REQUIRE(*test.view->current_index == 0);
    test.model->move(30, 0, 2);
    REQUIRE(test.shown() == before);
    REQUIRE(*test.view->content_y == 210);
    test.model->move(0, 5, 2);
    REQUIRE(test.shown() == before);
    REQUIRE(*test.view->content_y == 210);
}

TEST_CASE("list_view animates moved and displaced rows")
{
    list_fixture test{20};
    const auto glide = [] {
        auto result = make_ptr<transition>();
        result->animate(&item::y, {}, {}, 100);
        return result;
    };
    auto move = glide();
    test.view->move_transition = move;
    test.model->move(0, 2);
    // Without a displaced transition the others jump.
    REQUIRE(test.shown().at(1) == 0);
    test.host_runtime.advance(50ms);
    REQUIRE(test.shown().at(0) == Approx(20));
    auto displaced = glide();
    test.view->displaced = displaced;
    test.host_runtime.advance(100ms);
    test.model->move(2, 0);
    test.host_runtime.advance(50ms);
    REQUIRE(test.shown().at(1) == Approx(10));
    REQUIRE(test.shown().at(0) == Approx(20));
}

TEST_CASE("repeater reorders its items in a move")
{
    runtime host_runtime;
    scene host{host_runtime, 200, 200};
    trackable<vector_model<int>> model{numbers(6)};
    auto host_column = host.content_item()->add<column>();
    int created{};
    auto items = host_column->add<repeater<int>>();
    items->set_target(host_column);
    items->set_delegate<item>(
        [&](item& it, property<int>& index, property<int>& data) {
            ++created;
            it.width = it.height = 5;
            it.implicit_width = BIND((data, value), unit(value));
            it.implicit_height = BIND((index, value), unit(value));
        });
    items->set_model(model);
    auto last = host_column->add<item>();
    last->width = last->height = 5;
    const auto check = [&](std::vector<int> expected) {
        host_column->ensure_polished();
        for (int index = 0; index < 6; ++index)
        {
            const auto it = items->item_at(index);
            REQUIRE(*it->implicit_width == expected[index]);
            REQUIRE(*it->implicit_height == index);
            REQUIRE(*it->y == index * 5);
        }
        REQUIRE(*last->y == 30);
    };
    check({0, 1, 2, 3, 4, 5});
    model->move(0, 3);
    check({1, 2, 3, 0, 4, 5});
    model->move(1, 3, 2);
    check({1, 0, 4, 2, 3, 5});
    model->move(3, 0, 2);
    check({2, 3, 1, 0, 4, 5});
    model->move(0, 4, 2);
    check({1, 0, 4, 5, 2, 3});
    REQUIRE(created == 6);
}

TEST_CASE("tabs and menu rows created by a repeater move")
{
    runtime host_runtime;
    scene host{host_runtime, 400, 200};
    trackable<vector_model<std::string>> model{
        std::vector<std::string>{"a", "b", "c"}};
    auto bar = host.content_item()->add<tab_bar>();
    auto tabs = bar->add<repeater<std::string>>();
    tabs->set_target(bar);
    tabs->set_delegate<tab_button>(
        [](tab_button& it, property<int>&, property<std::string>& data) {
            it.text = BIND_EQ(data);
        });
    tabs->set_model(model);
    bar->current_index = 0;
    model->move(0, 2);
    REQUIRE(*bar->count == 3);
    const auto text_at = [&](int index) {
        return *static_pointer_cast<tab_button>(bar->item_at(index))->text;
    };
    REQUIRE(text_at(0) == "b");
    REQUIRE(text_at(2) == "a");
}

TEST_CASE("combo_box shows moved rows and keeps its index")
{
    runtime host_runtime;
    trackable<vector_model<std::string>> model{
        std::vector<std::string>{"a", "b", "c", "d"}};
    combo_box combo;
    combo.set_model(model);
    combo.current_index = 1;
    model->move(1, 2);
    REQUIRE(*combo.current_index == 1);
    REQUIRE(*combo.current_text == "c");
    REQUIRE(combo.text_at(2) == "b");
    model->move(3, 0);
    REQUIRE(combo.text_at(0) == "d");
}

TEST_CASE("menu rows move")
{
    runtime host_runtime;
    scene host{host_runtime, 400, 400};
    trackable<vector_model<std::string>> model{
        std::vector<std::string>{"a", "b", "c"}};
    auto list = host.content_item()->add<menu>();
    auto first = list->add<menu_item>();
    first->text = "first";
    auto items = list->add<repeater<std::string>>();
    items->set_target(list);
    items->set_delegate<menu_item>(
        [](menu_item& it, property<int>&, property<std::string>& data) {
            it.text = BIND_EQ(data);
        });
    items->set_model(model);
    list->open();
    const auto texts = [&] {
        std::string result;
        unit bottom{-1};
        for (int index = 0; index < *list->count; ++index)
        {
            REQUIRE(*list->item_at(index)->y > bottom);
            bottom = *list->item_at(index)->y;
            result += list->menu_item_at(index)->text->substr(0, 1);
        }
        return result;
    };
    REQUIRE(texts() == "fabc");
    model->move(0, 2);
    REQUIRE(texts() == "fbca");
    model->move(2, 0);
    REQUIRE(texts() == "fabc");
    list->move_item(3, 0);
    REQUIRE(texts() == "cfab");
}
