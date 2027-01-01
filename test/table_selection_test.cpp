#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <random>
#include <set>
#include <string>
#include <vector>

using namespace circle;

// The keys were measured with Qt Quick 6.10.

namespace {

using base = table_view_base;
using cells = std::vector<table_cell>;
using text_model = vector_table_model<std::string>;

struct fixture
{
    runtime host_runtime;
    scene host{host_runtime, 600, 400};
    trackable<text_model> model{3};
    tracking_ptr<table_view<std::string>> view{
        host.content_item()->add<table_view<std::string>>()};
    int changes{};

    fixture()
    {
        for (int row = 0; row < 6; ++row)
        {
            model->append_row({});
        }
        view->width = 300;
        view->height = 200;
        view->set_delegate<item>([](item& it, property<int>&, property<int>&,
                                    property<std::string>&) {
            it.implicit_width = 60;
            it.implicit_height = 20;
        });
        view->set_model(model);
        view->selection_changed += [this] { ++changes; };
        view->force_active_focus();
    }

    void key(key_code code, key_modifiers modifiers = key_modifiers::none)
    {
        key_event event{code};
        event.modifiers = modifiers;
        host.send_key_event(event);
    }
    void send(pointer_event_type type, float column, float row,
              key_modifiers modifiers)
    {
        pointer_event event;
        event.type = type;
        event.position = {column * 60 + 10, row * 20 + 10};
        event.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        event.modifiers = modifiers;
        host.send_pointer_event(event);
    }
    void click(int row, int column,
               key_modifiers modifiers = key_modifiers::none)
    {
        drag(row, column, row, column, modifiers);
    }
    void drag(int row, int column, int to_row, int to_column,
              key_modifiers modifiers = key_modifiers::none)
    {
        const auto at = [](int value) { return static_cast<float>(value); };
        send(pointer_event_type::press, at(column), at(row), modifiers);
        if (row != to_row || column != to_column)
        {
            send(pointer_event_type::move, at(to_column), at(to_row),
                 modifiers);
        }
        send(pointer_event_type::release, at(to_column), at(to_row), modifiers);
    }
    bool shows(int row, int column)
    {
        const auto it = view->item_at_cell({row, column});
        REQUIRE(it);
        const auto& state = it->attached<table_cell_state>();
        REQUIRE(*state.selected == view->is_selected({row, column}));
        REQUIRE(*state.current ==
                (row == *view->current_row && column == *view->current_column));
        return *state.selected;
    }
};

constexpr auto shift_key = key_modifiers::left_shift;
constexpr auto control_key = key_modifiers::left_control;

} // namespace

TEST_CASE("Shift with the arrow keys extends the selection of a table")
{
    fixture test;
    auto& view = *test.view;
    test.key(key_code::down);
    REQUIRE_FALSE(view.has_selection());
    test.key(key_code::down, shift_key);
    REQUIRE(view.selected_cells() == cells{{0, 0}, {1, 0}});
    test.key(key_code::right, shift_key);
    REQUIRE(view.selected_cells() == cells{{0, 0}, {0, 1}, {1, 0}, {1, 1}});
    REQUIRE(test.shows(1, 1));
    REQUIRE_FALSE(test.shows(2, 2));
    test.key(key_code::up, shift_key);
    REQUIRE(view.selected_cells() == cells{{0, 0}, {0, 1}});
    test.key(key_code::down);
    REQUIRE_FALSE(view.has_selection());
    REQUIRE_FALSE(test.shows(0, 0));
    test.key(key_code::end, shift_key);
    REQUIRE(view.selected_cells() == cells{{1, 1}, {1, 2}});
    REQUIRE(test.changes == 5);

    view.selection_mode = base::single_selection;
    test.key(key_code::down, shift_key);
    REQUIRE_FALSE(view.has_selection());
    REQUIRE(*view.current_row == 2);
}

TEST_CASE("a table selects whole rows or columns")
{
    fixture test;
    auto& view = *test.view;
    view.selection_behavior = base::select_rows;
    test.key(key_code::down);
    test.key(key_code::down, shift_key);
    REQUIRE(view.selected_rows() == std::vector{0, 1});
    REQUIRE(view.selected_cells().size() == 6);
    test.model->insert_column(1);
    REQUIRE(view.is_selected({0, 1}));
    REQUIRE(view.selected_cells().size() == 8);
    view.selection_behavior = base::select_columns;
    REQUIRE_FALSE(view.has_selection());
    view.select({2, 1}, {2, 1});
    REQUIRE(view.selected_rows().size() == 6);
    view.selection_behavior = base::selection_disabled;
    view.select({2, 1}, {2, 1});
    test.key(key_code::down, shift_key);
    REQUIRE_FALSE(view.has_selection());
}

TEST_CASE("select() applies commands to rectangles of cells")
{
    fixture test;
    auto& view = *test.view;
    view.select({2, 2}, {0, 0});
    REQUIRE(view.selected_cells().size() == 9);
    view.select({1, 1}, {1, 1}, base::deselect);
    REQUIRE_FALSE(view.is_selected({1, 1}));
    REQUIRE(view.selected_cells().size() == 8);
    view.select({1, 1}, {1, 1}, base::toggle);
    REQUIRE(view.selected_cells().size() == 9);
    view.select({5, 0}, {5, 1}, base::add_to_selection);
    REQUIRE(view.selected_rows() == std::vector{0, 1, 2, 5});
    view.select({9, 0}, {9, 0});
    REQUIRE(view.selected_cells().size() == 11);
    view.selection_mode = base::contiguous_selection;
    view.select({0, 0}, {1, 0});
    view.select({3, 0}, {3, 0}, base::add_to_selection);
    REQUIRE(view.selected_cells() == cells{{3, 0}});
    view.select_all();
    REQUIRE(view.selected_cells().size() == 18);
    view.clear_selection();
    REQUIRE_FALSE(view.has_selection());
}

TEST_CASE("the mouse selects cells when the table allows it")
{
    fixture test;
    auto& view = *test.view;
    test.click(1, 1);
    REQUIRE(*view.current_row == 1);
    REQUIRE_FALSE(view.has_selection());
    view.select({0, 0}, {0, 0});
    test.click(2, 2);
    REQUIRE_FALSE(view.has_selection());

    view.select_by_mouse = true;
    test.click(1, 1);
    REQUIRE(view.selected_cells() == cells{{1, 1}});
    test.click(2, 2, shift_key);
    REQUIRE(view.selected_cells() == cells{{1, 1}, {1, 2}, {2, 1}, {2, 2}});
    test.click(4, 0, control_key);
    REQUIRE(view.selected_cells().size() == 5);
    test.click(1, 1, control_key);
    REQUIRE(view.selected_cells() == cells{{1, 2}, {2, 1}, {2, 2}, {4, 0}});
    test.drag(0, 0, 1, 1);
    REQUIRE(view.selected_cells() == cells{{0, 0}, {0, 1}, {1, 0}, {1, 1}});
    REQUIRE(*view.current_row == 1);
    test.drag(4, 1, 4, 2, control_key);
    REQUIRE(view.selected_cells().size() == 6);
    test.click(3, 0);
    REQUIRE(view.selected_cells() == cells{{3, 0}});
}

TEST_CASE("dragging a selection scrolls the table")
{
    fixture test;
    auto& view = *test.view;
    view.height = 60;
    view.select_by_mouse = true;
    test.send(pointer_event_type::press, 0, 0, key_modifiers::none);
    test.send(pointer_event_type::move, 0, 1, key_modifiers::none);
    REQUIRE(*view.content_y == 0);
    test.send(pointer_event_type::move, 0, 4, key_modifiers::none);
    REQUIRE(*view.content_y == 40);
    test.send(pointer_event_type::release, 0, 4, key_modifiers::none);
    REQUIRE(view.selected_rows() == std::vector{0, 1, 2, 3, 4});
}

TEST_CASE("the selection of a table stays with its cells")
{
    std::mt19937 random{5};
    const auto pick = [&](int limit) {
        return std::uniform_int_distribution{0, limit}(random);
    };
    fixture test;
    auto& view = *test.view;
    // Every cell holds its own name.
    int names{};
    test.model->clear();
    const auto new_row = [&] {
        std::vector<std::string> row;
        for (int column = 0; column < test.model->columns(); ++column)
        {
            row.push_back(std::to_string(++names));
        }
        return row;
    };
    for (int row = 0; row < 8; ++row)
    {
        test.model->append_row(new_row());
    }
    std::set<std::string> expected;
    const auto selected = [&] {
        std::set<std::string> result;
        for (const auto cell : view.selected_cells())
        {
            result.insert(test.model->at(cell.row, cell.column));
        }
        return result;
    };
    for (int step = 0; step < 600; ++step)
    {
        const int rows = test.model->rows();
        const int columns = test.model->columns();
        switch (pick(4))
        {
        case 0:
            test.model->insert_row(pick(rows), new_row());
            break;
        case 1:
            if (rows > 3)
            {
                const int first = pick(rows - 2);
                for (int column = 0; column < columns; ++column)
                {
                    expected.erase(test.model->at(first, column));
                    expected.erase(test.model->at(first + 1, column));
                }
                test.model->remove_rows(first, 2);
            }
            break;
        default:
        {
            const table_cell a{pick(rows - 1), pick(columns - 1)};
            const table_cell b{pick(rows - 1), pick(columns - 1)};
            const bool adds = pick(1) == 0;
            view.select(a, b, adds ? base::add_to_selection : base::deselect);
            for (int row = std::min(a.row, b.row);
                 row <= std::max(a.row, b.row); ++row)
            {
                for (int column = std::min(a.column, b.column);
                     column <= std::max(a.column, b.column); ++column)
                {
                    const auto name = test.model->at(row, column);
                    adds ? void(expected.insert(name))
                         : void(expected.erase(name));
                }
            }
        }
        }
        REQUIRE(selected() == expected);
    }
}

TEST_CASE("the selection of a table follows moved rows")
{
    for (int from = 0; from < 7; ++from)
    {
        for (int to = 0; to < 7; ++to)
        {
            trackable<vector_model<int>> list{
                std::vector<int>{0, 1, 2, 3, 4, 5, 6, 7}};
            trackable<list_table_model<int, int>> table{
                list, std::vector<std::function<int(const int&)>>{
                          [](int value) { return value; }}};
            trackable<table_view<int>> view;
            view->set_model(table);
            view->select({2, 0}, {5, 0});
            list->move(from, to, 2);
            std::set<int> selected;
            for (const auto cell : view->selected_cells())
            {
                selected.insert(list->at(cell.row));
            }
            REQUIRE(selected == std::set{2, 3, 4, 5});
        }
    }
}

TEST_CASE("selecting everything is cheap in a huge table")
{
    struct huge : table_model<int>
    {
        int rows() const override { return 1000000; }
        int columns() const override { return 1000; }
        int at(int row, int) const override { return row; }
    };
    trackable<huge> model;
    trackable<table_view<int>> view;
    view->set_model(model);
    view->select_all();
    view->select({5, 5}, {5, 5}, base::toggle);
    REQUIRE(view->is_selected({999999, 999}));
    REQUIRE_FALSE(view->is_selected({5, 5}));
}

TEST_CASE("a tree selects rows with the keys")
{
    runtime host_runtime;
    scene host{host_runtime, 400, 400};
    trackable<vector_tree_model<std::string>> model{1};
    const auto top = model->append(root_node, {"a"});
    model->append(top, {"a1"});
    model->append(root_node, {"b"});
    auto view = host.content_item()->add<tree_view<std::string>>();
    view->width = view->height = 200;
    view->selection_behavior = base::select_rows;
    view->set_model(model);
    view->force_active_focus();
    const auto press = [&](key_code code, key_modifiers modifiers) {
        key_event event{code};
        event.modifiers = modifiers;
        host.send_key_event(event);
    };
    press(key_code::down, key_modifiers::none);
    press(key_code::down, shift_key);
    REQUIRE(view->selected_rows() == std::vector{0, 1});
    const auto delegate =
        static_pointer_cast<tree_view_delegate>(view->item_at_cell({0, 0}));
    REQUIRE(*delegate->highlighted);
    // Expanding a row does not select what appears.
    view->expand(0);
    REQUIRE(view->selected_rows() == std::vector{0, 2});
}
