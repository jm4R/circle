#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <string>
#include <vector>

using namespace circle;

// Measured with Qt Quick 6.10.

namespace {

using base = table_view_base;
using text_model = vector_table_model<std::string>;

struct fixture
{
    runtime host_runtime;
    scene host{host_runtime, 600, 400};
    trackable<text_model> model{3};
    tracking_ptr<table_view<std::string>> view{
        host.content_item()->add<table_view<std::string>>()};
    tracking_ptr<text_field> other{host.content_item()->add<text_field>()};
    std::vector<std::string> commits;

    fixture()
    {
        other->y = 300;
        for (int row = 0; row < 6; ++row)
        {
            const auto name = std::to_string(row);
            model->append_row({"a" + name, "b" + name, "c" + name});
        }
        view->width = 300;
        view->height = 200;
        view->set_delegate<item>([](item& it, property<int>&, property<int>&,
                                    property<std::string>&) {
            it.implicit_width = 60;
            it.implicit_height = 20;
        });
        view->set_model(model);
        view->set_editor<text_field>(
            [](text_field& editor, const std::string& value) {
                editor.text = value;
                editor.select_all();
            },
            [this](table_cell cell, text_field& editor) {
                commits.push_back(*editor.text);
                model->set(cell.row, cell.column, *editor.text);
            });
        view->force_active_focus();
    }

    void key(key_code code, key_modifiers modifiers = key_modifiers::none,
             const std::string& text = {})
    {
        key_event event{code};
        event.modifiers = modifiers;
        event.text = text;
        host.send_key_event(event);
    }
    void type(const std::string& text)
    {
        text_input_event event;
        event.text = text;
        host.send_text_input_event(event);
    }
    void click(int row, int column, std::uint8_t count = 1)
    {
        pointer_event event;
        event.position = {column * 60.f + 30, row * 20.f + 10};
        event.button = mouse_button::left;
        event.click_count = count;
        event.type = pointer_event_type::press;
        host.send_pointer_event(event);
        event.type = pointer_event_type::release;
        host.send_pointer_event(event);
    }
    void double_click(int row, int column)
    {
        click(row, column);
        click(row, column, 2);
    }
    std::string editor_text()
    {
        const auto editor =
            dynamic_cast<text_field*>(view->editor_item().get());
        return editor ? *editor->text : "";
    }
    table_cell current() { return {*view->current_row, *view->current_column}; }
};

} // namespace

TEST_CASE("a double click opens the editor of a cell and Return commits it")
{
    fixture test;
    auto& view = *test.view;
    test.double_click(1, 1);
    REQUIRE(*view.editing_cell == table_cell{1, 1});
    REQUIRE(test.editor_text() == "b1");
    const auto editor = view.editor_item();
    REQUIRE(*editor->active_focus);
    REQUIRE(rect{*editor->x, *editor->y, *editor->width, *editor->height} ==
            rect{60, 20, 60, 20});
    const auto cell = view.item_at_cell({1, 1});
    REQUIRE(*cell->attached<table_cell_state>().editing);
    test.type("x");
    REQUIRE(test.model->at(1, 1) == "b1");
    test.key(key_code::return_key);
    REQUIRE(test.model->at(1, 1) == "x");
    REQUIRE_FALSE(view.editor_item());
    REQUIRE_FALSE(view.editing_cell->is_valid());
    REQUIRE_FALSE(*cell->attached<table_cell_state>().editing);
    REQUIRE(*view.active_focus);
    test.host.content_item()->polish_tree();
    REQUIRE_FALSE(editor);
}

TEST_CASE("keys open, cancel and move the editor of a table")
{
    fixture test;
    auto& view = *test.view;
    view.current_row = view.current_column = 1;
    test.key(key_code::f2);
    test.type("y");
    test.key(key_code::escape);
    REQUIRE(test.commits.empty());
    REQUIRE(*view.active_focus);
    test.key(key_code::return_key);
    REQUIRE(test.editor_text() == "b1");
    // The arrows belong to the editor.
    test.key(key_code::down);
    REQUIRE(test.current() == table_cell{1, 1});
    test.type("z");
    test.key(key_code::tab);
    REQUIRE(test.model->at(1, 1) == "z");
    REQUIRE(*view.editing_cell == table_cell{1, 2});
    REQUIRE(test.editor_text() == "c1");
    test.key(key_code::tab);
    REQUIRE(*view.editing_cell == table_cell{2, 0});
    REQUIRE(test.current() == table_cell{2, 0});
    test.key(key_code::tab, key_modifiers::left_shift);
    REQUIRE(*view.editing_cell == table_cell{1, 2});
    REQUIRE(*view.editor_item()->active_focus);
    REQUIRE(test.commits == std::vector<std::string>{"z", "c1", "a2"});
    REQUIRE(view.edit({5, 2}));
    test.key(key_code::tab);
    REQUIRE_FALSE(view.editor_item());
    REQUIRE(*view.active_focus);
}

TEST_CASE("leaving the editor of a table commits it")
{
    fixture test;
    auto& view = *test.view;
    REQUIRE(view.edit({0, 0}));
    test.type("q");
    test.other->force_active_focus();
    REQUIRE(test.model->at(0, 0) == "q");
    REQUIRE_FALSE(view.editor_item());
    REQUIRE(*test.other->active_focus);

    REQUIRE(view.edit({1, 1}));
    test.type("w");
    test.click(3, 2);
    REQUIRE(test.model->at(1, 1) == "w");
    REQUIRE(test.current() == table_cell{3, 2});

    REQUIRE(view.edit({1, 1}));
    test.type("e");
    view.close_editor();
    REQUIRE(test.model->at(1, 1) == "w");
    REQUIRE(view.edit({2, 1}));
    test.type("r");
    REQUIRE(view.edit({2, 2}));
    REQUIRE(test.model->at(2, 1) == "r");
}

TEST_CASE("edit_triggers decide what opens an editor")
{
    fixture test;
    auto& view = *test.view;
    view.edit_triggers = base::no_edit_triggers;
    test.double_click(1, 1);
    test.key(key_code::f2);
    REQUIRE_FALSE(view.editor_item());

    view.edit_triggers = base::selected_tapped;
    test.click(2, 2);
    REQUIRE_FALSE(view.editor_item());
    test.click(2, 2);
    REQUIRE(*view.editing_cell == table_cell{2, 2});
    view.close_editor();

    view.edit_triggers = base::any_key_pressed;
    test.key(key_code::down);
    REQUIRE_FALSE(view.editor_item());
    test.key(key_code::k, key_modifiers::left_control, "k");
    REQUIRE_FALSE(view.editor_item());
    test.key(key_code::k, key_modifiers::none, "k");
    REQUIRE(test.editor_text() == "k");
    test.key(key_code::return_key);
    REQUIRE(test.model->at(3, 2) == "k");
}

TEST_CASE("only editable cells get an editor")
{
    fixture test;
    auto& view = *test.view;
    view.set_editable([](table_cell cell) { return cell.column != 1; });
    REQUIRE_FALSE(view.edit({0, 1}));
    REQUIRE_FALSE(view.edit({0, 7}));
    test.double_click(1, 1);
    REQUIRE_FALSE(view.editor_item());
    REQUIRE(view.edit({0, 0}));
    test.key(key_code::tab);
    REQUIRE(*view.editing_cell == table_cell{0, 2});

    fixture plain;
    trackable<table_view<std::string>> without;
    without->set_model(plain.model);
    REQUIRE_FALSE(without->edit({0, 0}));
}

TEST_CASE("the editor of a table follows its cell")
{
    fixture test;
    auto& view = *test.view;
    REQUIRE(view.edit({2, 1}));
    test.type("new");
    test.model->insert_row(0, {});
    REQUIRE(*view.editing_cell == table_cell{3, 1});
    REQUIRE(*view.editor_item()->y == 60);
    REQUIRE(test.editor_text() == "new");
    view.set_column_width(0, 100);
    REQUIRE(*view.editor_item()->x == 100);
    test.key(key_code::return_key);
    REQUIRE(test.model->at(3, 1) == "new");

    REQUIRE(view.edit({3, 1}));
    test.model->remove_rows(3);
    REQUIRE_FALSE(view.editor_item());
    REQUIRE(test.commits.size() == 1);
    REQUIRE(view.edit({0, 0}));
    test.model->clear();
    REQUIRE_FALSE(view.editor_item());
    REQUIRE(test.commits.size() == 1);
}

TEST_CASE("a commit may change the whole model of a table")
{
    fixture test;
    auto& view = *test.view;
    view.set_editor<text_field>(
        [](text_field& editor, const std::string& value) {
            editor.text = value;
        },
        [&](table_cell, text_field&) { test.model->clear(); });
    REQUIRE(view.edit({0, 0}));
    test.key(key_code::tab);
    REQUIRE(*view.rows == 0);
    REQUIRE_FALSE(view.editor_item());
}

TEST_CASE("a table may use a combo_box as its editor")
{
    fixture test;
    auto& view = *test.view;
    view.set_editor<combo_box>(
        [](combo_box& editor, const std::string& value) {
            editor.model = std::vector<std::string>{"b0", "b1", "other"};
            editor.editable = true;
            editor.current_index = editor.find(value);
        },
        [&](table_cell cell, combo_box& editor) {
            test.model->set(cell.row, cell.column, *editor.current_text);
        });
    REQUIRE(view.edit({1, 1}));
    REQUIRE(*view.editor_item()->active_focus);
    auto& editor = static_cast<combo_box&>(*view.editor_item());
    REQUIRE(*editor.current_text == "b1");
    editor.select_all();
    test.type("oth");
    test.key(key_code::return_key);
    REQUIRE(test.model->at(1, 1) == "other");
    REQUIRE_FALSE(view.editor_item());
}

TEST_CASE("a tree edits its nodes beside their arrows")
{
    runtime host_runtime;
    scene host{host_runtime, 400, 400};
    trackable<vector_tree_model<std::string>> model{1};
    const auto top = model->append(root_node, {"a"});
    const auto child = model->append(top, {"a1"});
    auto view = host.content_item()->add<tree_view<std::string>>();
    view->width = view->height = 200;
    view->set_model(model);
    view->set_editor<text_field>(
        [](text_field& editor, const tree_item<std::string>& item) {
            editor.text = item.value;
            editor.select_all();
        },
        [&](table_cell cell, text_field& editor) {
            model->set(view->node_at(cell.row), cell.column, *editor.text);
        });
    view->expand(0);
    const unit height = view->row_height(0);
    const auto double_click = [&](float x, float y) {
        for (const std::uint8_t count : {1, 2})
        {
            pointer_event event;
            event.position = {x, y};
            event.button = mouse_button::left;
            event.click_count = count;
            event.type = pointer_event_type::press;
            host.send_pointer_event(event);
            event.type = pointer_event_type::release;
            host.send_pointer_event(event);
        }
    };
    // Editing wins over expanding, except on the arrow.
    double_click(50, height * 1.5f);
    REQUIRE(*view->editing_cell == table_cell{1, 0});
    REQUIRE(*view->editor_item()->x == 40);
    text_input_event typed;
    typed.text = "renamed";
    host.send_text_input_event(typed);
    key_event enter{key_code::return_key};
    host.send_key_event(enter);
    REQUIRE(model->at(child, 0) == "renamed");
    REQUIRE(view->edit({1, 0}));
    view->collapse(0);
    REQUIRE_FALSE(view->editor_item());
}
