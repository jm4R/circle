#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <map>
#include <string>
#include <vector>

using namespace circle;

// Sizes and positions measured with Qt Quick 6.10.

namespace {

using text_model = vector_table_model<std::string>;
using text_rows = std::vector<std::vector<std::string>>;

struct fixture
{
    runtime host_runtime;
    scene host{host_runtime, 600, 600};
    trackable<text_model> model{4};
    tracking_ptr<table_view<std::string>> view{
        host.content_item()->add<table_view<std::string>>()};
    int created{};

    explicit fixture(int row_count = 50)
    {
        for (int row = 0; row < row_count; ++row)
        {
            model->append_row(line(std::to_string(row)));
        }
        view->width = 200;
        view->height = 100;
        view->column_spacing = 2;
        view->row_spacing = 1;
        view->set_delegate<item>([this](item& it, property<int>& row,
                                        property<int>& column,
                                        property<std::string>& data) {
            ++created;
            it.add<label>()->text = BIND_EQ(data);
            it.implicit_width = BIND(
                (row, r), (column, c),
                unit(40 + c * 20 + (r == 1 ? 15 : 0) + (r == 30 ? 100 : 0)));
            it.implicit_height =
                BIND((row, r), (column, c),
                     unit(20 + (c == 1 ? 5 : 0) + (r == 3 ? 10 : 0)));
        });
        view->set_model(model);
    }

    static std::vector<std::string> line(const std::string& name)
    {
        return {"a" + name, "b" + name, "c" + name, "d" + name};
    }
    std::string text_at(int row, int column)
    {
        const auto it = view->item_at_cell({row, column});
        if (!it)
        {
            return "";
        }
        const auto text = it->children().empty() ? it : it->children().front();
        return *static_pointer_cast<label>(text)->text;
    }
    rect place(int row, int column)
    {
        const auto it = view->item_at_cell({row, column});
        REQUIRE(it);
        return {*it->x - *view->content_x, *it->y - *view->content_y,
                *it->width, *it->height};
    }
    void click(float x, float y)
    {
        send(pointer_event_type::press, x, y);
        send(pointer_event_type::release, x, y);
    }
    void send(pointer_event_type type, float x, float y)
    {
        pointer_event event;
        event.type = type;
        event.position = {x, y};
        event.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        host.send_pointer_event(event);
    }
    bool key(key_code code)
    {
        key_event event{code};
        host.send_key_event(event);
        return event.accepted;
    }
    table_cell current() { return {*view->current_row, *view->current_column}; }
};

} // namespace

TEST_CASE("table_view takes the sizes of the cells in view")
{
    fixture test;
    auto& view = *test.view;
    REQUIRE(*view.rows == 50);
    REQUIRE(*view.columns == 4);
    REQUIRE(view.column_width(0) == 55);
    REQUIRE(view.column_width(1) == 75);
    REQUIRE(view.column_width(2) == 95);
    REQUIRE(view.column_width(3) == -1);
    REQUIRE(view.row_height(0) == 25);
    REQUIRE(view.row_height(3) == 35);
    REQUIRE(view.row_height(4) == -1);
    REQUIRE(*view.right_column == 2);
    REQUIRE(*view.bottom_row == 3);
    REQUIRE(test.place(1, 1) == rect{57, 26, 75, 25});
    REQUIRE(test.text_at(1, 1) == "b1");
    REQUIRE(*view.content_height == Approx(27.5 * 50 + 49));

    const int created = test.created;
    view.content_x = 60;
    REQUIRE(*view.left_column == 1);
    REQUIRE(*view.right_column == 3);
    REQUIRE(test.place(0, 1) == rect{-3, 0, 75, 25});
    view.content_x = 0;
    view.content_y = 500;
    REQUIRE(*view.top_row > 10);
    REQUIRE(test.text_at(*view.top_row, 0) ==
            "a" + std::to_string(*view.top_row));
    // Cells are recycled, and columns keep the width they got.
    REQUIRE(test.created <= created + 8);
    REQUIRE(view.column_width(0) == 55);
}

TEST_CASE("table_view keeps rows in place while it measures others")
{
    fixture test;
    auto& view = *test.view;
    view.position_view_at_column(3, table_view_base::end);
    REQUIRE(test.place(0, 3).x + view.column_width(3) == Approx(200));
    view.position_view_at_column(0, table_view_base::beginning);
    view.position_view_at_row(49, table_view_base::end);
    REQUIRE(test.place(49, 1).y + 25 == Approx(100));
    while (*view.content_y > 0)
    {
        const int row = *view.top_row;
        const auto before = test.place(row, *view.left_column).y;
        view.content_y = std::max(unit{0}, *view.content_y - 7);
        if (*view.content_y > 0 && *view.bottom_row >= row)
        {
            REQUIRE(test.place(row, *view.left_column).y ==
                    Approx(before + 7).margin(0.01));
        }
    }
    REQUIRE(*view.top_row == 0);
    REQUIRE(*view.content_height == Approx(25 * 50 + 10 + 49));
}

TEST_CASE("table_view uses explicit and provided sizes")
{
    fixture test;
    auto& view = *test.view;
    view.set_column_width(1, 100);
    view.set_row_height(2, 50);
    REQUIRE(view.column_width(1) == 100);
    REQUIRE(view.explicit_column_width(1) == 100);
    REQUIRE(view.explicit_column_width(0) == -1);
    REQUIRE(test.place(2, 1).height == 50);
    view.clear_column_widths();
    view.clear_row_heights();
    REQUIRE(view.column_width(1) == 75);
    REQUIRE(view.row_height(2) == 25);

    view.set_column_width_provider([](int column) {
        return column == 0 ? 30 : column == 2 ? 0 : -1;
    });
    REQUIRE(view.column_width(0) == 30);
    REQUIRE(view.column_width(1) == 75);
    REQUIRE(view.column_width(2) == 0);
    // The hidden column takes its spacing with it.
    REQUIRE(test.place(0, 3).x == 30 + 2 + 75 + 2);
    REQUIRE(*view.content_width == 30 + 2 + 75 + 2 + view.column_width(3));
}

TEST_CASE("table_view measures again on request")
{
    fixture test;
    auto& view = *test.view;
    view.position_view_at_row(30, table_view_base::beginning);
    REQUIRE(view.column_width(0) == 55);
    view.force_layout();
    REQUIRE(view.column_width(0) == 140);
    REQUIRE(*view.top_row == 30);
}

TEST_CASE("table_view follows changes of the model")
{
    fixture test;
    auto& view = *test.view;
    view.current_row = 2;
    view.current_column = 1;
    const auto shown = view.item_at_cell({2, 1});
    test.model->insert_row(0, fixture::line("n"));
    REQUIRE(test.text_at(0, 0) == "an");
    REQUIRE(test.current() == table_cell{3, 1});
    REQUIRE(view.item_at_cell({3, 1}) == shown);
    test.model->remove_rows(0, 2);
    REQUIRE(test.text_at(0, 0) == "a1");
    REQUIRE(test.current() == table_cell{1, 1});
    test.model->set(0, 2, "new");
    REQUIRE(test.text_at(0, 2) == "new");
    test.model->insert_column(0, "x");
    REQUIRE(test.text_at(1, 0) == "x");
    REQUIRE(test.text_at(1, 1) == "a2");
    REQUIRE(test.current() == table_cell{1, 2});
    test.model->remove_columns(0, 2);
    REQUIRE(test.text_at(1, 0) == "b2");
    REQUIRE(*view.columns == 3);
    test.model->remove_rows(1);
    REQUIRE(*view.current_row == -1);
    test.model->clear();
    REQUIRE(*view.rows == 0);
    REQUIRE(*view.content_height == 0);
    REQUIRE(*view.top_row == -1);
}

TEST_CASE("table_view releases a destroyed model")
{
    fixture test;
    {
        trackable<text_model> brief{1, text_rows{{"only"}}};
        test.view->set_model(brief);
        REQUIRE(test.text_at(0, 0) == "only");
    }
    REQUIRE(*test.view->rows == 0);
    test.view->polish_tree();
    REQUIRE(test.view->children().empty());
}

TEST_CASE("a delegate may change the model of its table")
{
    fixture test{3};
    bool changed{};
    test.view->set_delegate<label>([&](label& it, property<int>& row,
                                       property<int>&,
                                       property<std::string>& data) {
        it.text = BIND_EQ(data);
        if (*row == 1 && !changed)
        {
            changed = true;
            test.model->append_row(fixture::line("late"));
        }
    });
    REQUIRE(*test.view->rows == 4);
    REQUIRE(test.text_at(3, 0) == "alate");
}

TEST_CASE("table_view moves the current cell with keys")
{
    fixture test;
    auto& view = *test.view;
    view.force_active_focus();
    REQUIRE(test.key(key_code::down));
    REQUIRE(test.current() == table_cell{0, 0});
    REQUIRE(test.key(key_code::down));
    REQUIRE(test.key(key_code::right));
    REQUIRE(test.current() == table_cell{1, 1});
    REQUIRE(test.key(key_code::end));
    REQUIRE(test.current() == table_cell{1, 3});
    REQUIRE(*view.right_column == 3);
    REQUIRE_FALSE(test.key(key_code::right));
    REQUIRE(test.key(key_code::page_down));
    const int page = *view.current_row;
    REQUIRE(page > 2);
    REQUIRE(*view.bottom_row >= page);
    REQUIRE(test.place(page, 3).y + view.row_height(page) <= 100.01f);
    REQUIRE(test.key(key_code::page_up));
    REQUIRE(*view.current_row < page);
    REQUIRE(test.key(key_code::home));
    REQUIRE(*view.current_column == 0);
    REQUIRE(*view.content_x == 0);
}

TEST_CASE("table_view reports clicks and tells them from drags")
{
    fixture test;
    auto& view = *test.view;
    std::vector<table_cell> clicks;
    view.cell_clicked += [&](table_cell cell) { clicks.push_back(cell); };
    test.click(60, 30);
    REQUIRE(clicks == std::vector{table_cell{1, 1}});
    REQUIRE(test.current() == table_cell{1, 1});
    REQUIRE(*view.active_focus);
    test.click(56, 30); // the spacing
    test.send(pointer_event_type::press, 60, 60);
    test.send(pointer_event_type::move, 60, 30);
    test.send(pointer_event_type::release, 60, 30);
    REQUIRE(clicks.size() == 1);
    REQUIRE(*view.content_y > 0);
    REQUIRE(view.cell_at_position(-1, 5) == table_cell{});
}

TEST_CASE("table_view lets the user resize columns and rows")
{
    fixture test;
    auto& view = *test.view;
    const auto drag = [&](float x, float y, float to_x, float to_y) {
        test.send(pointer_event_type::press, x, y);
        test.send(pointer_event_type::move, to_x, to_y);
        test.send(pointer_event_type::release, to_x, to_y);
    };
    drag(54, 10, 74, 10);
    REQUIRE(view.column_width(0) == 55);
    view.content_x = 0;
    view.resizable_columns = true;
    test.send(pointer_event_type::move, 54, 10);
    REQUIRE(*view.cursor_shape == cursor_shape::split_h_cursor);
    drag(54, 10, 74, 10);
    REQUIRE(view.column_width(0) == 75);
    REQUIRE(*view.content_x == 0);
    REQUIRE(test.place(0, 1).x == 77);
    drag(78, 10, -100, 10);
    REQUIRE(view.column_width(0) == 10);
    view.resizable_rows = true;
    drag(40, 24, 40, 44);
    REQUIRE(view.row_height(0) == 45);
}

TEST_CASE("a synchronized table_view follows its table")
{
    fixture test;
    auto& view = *test.view;
    trackable<text_model> titles{4, text_rows{{"A", "B", "C", "D"}}};
    auto header = test.host.content_item()->add<table_view<std::string>>();
    header->y = 200;
    header->width = 200;
    header->height = 22;
    header->set_delegate<label>([](label& it, property<int>&, property<int>&,
                                   property<std::string>& data) {
        it.text = BIND_EQ(data);
        it.implicit_width = 90;
        it.implicit_height = 22;
    });
    header->set_model(titles);
    REQUIRE(header->column_width(0) == 90);
    header->sync_direction = table_view_base::sync_horizontally;
    header->sync_view = test.view;
    REQUIRE(header->column_width(0) == 55);
    REQUIRE(*header->item_at_cell({0, 1})->x == 57);
    REQUIRE(*header->item_at_cell({0, 1})->width == 75);
    REQUIRE(*header->content_height == 22);
    view.content_x = 60;
    REQUIRE(*header->content_x == 60);
    REQUIRE(*header->left_column == 1);
    header->content_x = 0;
    REQUIRE(*view.content_x == 0);
    header->resizable_columns = true;
    test.send(pointer_event_type::press, 54, 210);
    test.send(pointer_event_type::move, 84, 210);
    test.send(pointer_event_type::release, 84, 210);
    REQUIRE(view.column_width(0) == 85);
    REQUIRE(*header->item_at_cell({0, 1})->x == 87);
    view.content_y = 40;
    REQUIRE(*header->content_y == 0);
}

TEST_CASE("list_table_model shows a list as columns")
{
    struct person
    {
        std::string name;
        int age{};
    };
    runtime host_runtime;
    trackable<vector_model<person>> people{
        std::vector<person>{{"Ann", 30}, {"Bob", 40}}};
    trackable<list_table_model<person, std::string>> table{
        people, std::vector<std::function<std::string(const person&)>>{
                    &person::name, [](const person& value) {
                        return std::to_string(value.age);
                    }}};
    trackable<table_view<std::string>> view;
    view->width = view->height = 300;
    view->set_delegate<label>(
        [](label& it, property<int>&, property<int>&,
           property<std::string>& data) { it.text = BIND_EQ(data); });
    view->set_model(table);
    const auto text_at = [&](int row, int column) {
        return *static_pointer_cast<label>(view->item_at_cell({row, column}))
                    ->text;
    };
    REQUIRE(text_at(1, 0) == "Bob");
    REQUIRE(text_at(1, 1) == "40");
    people->append({"Cid", 50});
    REQUIRE(text_at(2, 1) == "50");
    people->move(2, 0);
    REQUIRE(text_at(0, 0) == "Cid");
    people->update(1, [](person& value) { value.age = 31; });
    REQUIRE(text_at(1, 1) == "31");
    REQUIRE(view->column_width(0) > 0);
}

TEST_CASE("header views name the columns and rows of a table")
{
    fixture test;
    auto& view = *test.view;
    auto& content = *test.host.content_item();
    auto top = content.add<horizontal_header_view>();
    top->y = 300;
    top->labels = std::vector<std::string>{"Name", "Size"};
    top->sync_view = test.view;
    auto side = content.add<vertical_header_view>();
    side->x = 300;
    side->sync_view = test.view;
    test.host.content_item()->polish_tree();

    REQUIRE(*top->columns == 4);
    REQUIRE(*top->width == 200);
    REQUIRE(*top->height == light_theme().small_control_height);
    REQUIRE(*top->item_at_cell({0, 1})->x == 57);
    REQUIRE(*top->item_at_cell({0, 1})->width == 75);
    REQUIRE(*side->rows == 50);
    REQUIRE(*side->height == 100);
    REQUIRE(*side->width > 10);
    REQUIRE(*side->item_at_cell({3, 0})->height == 35);

    view.content_y = 60;
    REQUIRE(*side->content_y == 60);
    REQUIRE(*top->content_y == 0);
    test.model->insert_column(0, "x");
    REQUIRE(*top->columns == 5);
    test.model->remove_rows(0, 10);
    REQUIRE(*side->rows == 40);

    std::vector<table_cell> clicks;
    top->cell_clicked += [&](table_cell cell) { clicks.push_back(cell); };
    test.click(10, 310);
    REQUIRE(clicks == std::vector{table_cell{0, 0}});
    REQUIRE_FALSE(*top->active_focus);
    REQUIRE(*view.current_column == -1);

    const unit width = view.column_width(0);
    test.send(pointer_event_type::press, width - 1, 310);
    test.send(pointer_event_type::move, width + 29, 310);
    test.send(pointer_event_type::release, width + 29, 310);
    REQUIRE(view.column_width(0) == width + 30);

    view.width = 260;
    REQUIRE(*top->width == 260);
}

TEST_CASE("a header view may outlive its table")
{
    runtime host_runtime;
    scene host{host_runtime, 300, 300};
    auto top = host.content_item()->add<horizontal_header_view>();
    {
        trackable<text_model> cells{2, text_rows{{"a", "b"}}};
        auto table = make_ptr<table_view<std::string>>();
        table->width = table->height = 100;
        table->set_delegate<label>(
            [](label& it, property<int>&, property<int>&,
               property<std::string>& data) { it.text = BIND_EQ(data); });
        table->set_model(cells);
        top->sync_view = tracking_ptr<table_view_base>{table};
        REQUIRE(*top->columns == 2);
    }
    REQUIRE_FALSE(*top->sync_view);
    top->content_x = 5;
    host.content_item()->polish_tree();
}
