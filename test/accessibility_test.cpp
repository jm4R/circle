#include "private/web_accessibility.hpp"

#include <circle/accessibility.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/combo_box.hpp>
#include <circle/controls/dial.hpp>
#include <circle/controls/double_spin_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/header_view.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/menu_bar.hpp>
#include <circle/controls/progress_bar.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/controls/scroll_bar.hpp>
#include <circle/controls/slider.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/grid_view.hpp>
#include <circle/list_view.hpp>
#include <circle/rectangle.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/table_view.hpp>
#include <circle/text.hpp>
#include <circle/tree_view.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

using namespace circle;

namespace {

class recording_adapter : public accessibility_adapter
{
public:
    void tree_changed(scene& owner) override
    {
        ++tree_changes;
        last_tree = owner.accessibility_tree();
    }
    void focus_changed(scene&, item* focused) override
    {
        focus_changes.push_back(focused);
    }
    void detached(scene&) override { ++detachments; }

    int tree_changes{};
    int detachments{};
    accessible_node last_tree;
    std::vector<item*> focus_changes;
};

const accessible_node* find_named(const accessible_node& node,
                                  const std::string& name)
{
    if (node.name == name)
    {
        return &node;
    }
    for (const auto& child : node.children)
    {
        if (const auto* found = find_named(child, name))
        {
            return found;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("Scenes expose a flattened semantic tree with control defaults")
{
    runtime host_runtime;
    scene view{400, 300};
    auto ok = view.content_item()->add<button>();
    ok->text = "OK";
    ok->x = 10;
    ok->y = 20;
    ok->width = 80;
    ok->height = 30;
    auto wrapper = view.content_item()->add<item>();
    auto caption = wrapper->add<text>();
    caption->text = "Volume";
    auto volume = wrapper->add<slider>();
    volume->value = 0.25f;
    auto group = view.content_item()->add<group_box>();
    group->title = "Mode";
    auto choice = group->add<radio_button>();
    choice->text = "Fast";
    choice->checked = true;
    auto hidden = view.content_item()->add<button>();
    hidden->text = "Hidden";
    hidden->visible = false;
    auto field = view.content_item()->add<text_field>();
    field->placeholder_text = "Search";
    field->text = "circle";

    const auto tree = view.accessibility_tree();
    REQUIRE(tree.role == accessible_role::pane);
    REQUIRE(tree.children.size() == 5);

    const auto& button_node = tree.children[0];
    REQUIRE(button_node.role == accessible_role::button);
    REQUIRE(button_node.name == "OK");
    REQUIRE(button_node.bounds.x == 10);
    REQUIRE(button_node.bounds.width == 80);
    REQUIRE(has_action(button_node.actions, accessible_action::press));
    REQUIRE(has_state(button_node.states, accessible_state::focusable));

    REQUIRE(tree.children[1].role == accessible_role::static_text);
    REQUIRE(tree.children[2].role == accessible_role::slider);
    REQUIRE(tree.children[2].value == "0.25");

    const auto& group_node = tree.children[3];
    REQUIRE(group_node.role == accessible_role::grouping);
    REQUIRE(group_node.name == "Mode");
    REQUIRE(group_node.children.size() == 1);
    REQUIRE(group_node.children[0].role == accessible_role::radio_button);
    REQUIRE(
        has_state(group_node.children[0].states, accessible_state::checked));

    const auto& field_node = tree.children[4];
    REQUIRE(field_node.role == accessible_role::editable_text);
    REQUIRE(field_node.value == "circle");
    REQUIRE(field_node.description == "Search");
    REQUIRE_FALSE(find_named(tree, "Hidden"));
}

TEST_CASE("Attached accessible properties override and ignore semantics")
{
    runtime host_runtime;
    scene view{400, 300};
    auto icon = view.content_item()->add<item>();
    auto& semantics = icon->attached<accessible>();
    semantics.role = accessible_role::graphic;
    semantics.name = "Logo";
    semantics.description = "Company logo";
    auto decorated = view.content_item()->add<button>();
    decorated->text = "Inner";
    decorated->attached<accessible>().ignored = true;
    auto inner = decorated->add<check_box>();
    inner->text = "Nested";
    inner->check_state = check_state::partially_checked;

    const auto tree = view.accessibility_tree();
    REQUIRE(tree.children.size() == 2);
    REQUIRE(tree.children[0].role == accessible_role::graphic);
    REQUIRE(tree.children[0].description == "Company logo");
    REQUIRE(tree.children[1].name == "Nested");
    REQUIRE(has_state(tree.children[1].states, accessible_state::mixed));
}

TEST_CASE("Accessibility actions operate controls through the scene")
{
    runtime host_runtime;
    scene view{400, 300};
    auto push = view.content_item()->add<button>();
    int clicks = 0;
    push->clicked += [&] { ++clicks; };
    auto toggle = view.content_item()->add<check_box>();
    auto level = view.content_item()->add<slider>();
    level->step_size = 0.5f;
    auto field = view.content_item()->add<text_field>();

    REQUIRE(view.perform_accessibility_action(*push, accessible_action::press));
    REQUIRE(clicks == 1);
    REQUIRE(
        view.perform_accessibility_action(*toggle, accessible_action::toggle));
    REQUIRE(*toggle->checked);
    REQUIRE(
        view.perform_accessibility_action(*level, accessible_action::increase));
    REQUIRE(*level->value == Approx(0.5f));
    REQUIRE(view.perform_accessibility_action(*field,
                                              accessible_action::set_focus));
    REQUIRE(*field->active_focus);
    REQUIRE_FALSE(
        view.perform_accessibility_action(*field, accessible_action::press));

    push->enabled = false;
    REQUIRE_FALSE(
        view.perform_accessibility_action(*push, accessible_action::press));
    REQUIRE(clicks == 1);
    REQUIRE(has_state(view.accessibility_tree().children[0].states,
                      accessible_state::disabled));
}

TEST_CASE("Accessibility adapters receive coalesced tree and focus updates")
{
    runtime host_runtime;
    scene view{200, 100};
    raster_target target{200, 100};
    recording_adapter adapter;
    view.set_accessibility_adapter(&adapter);
    REQUIRE(adapter.tree_changes == 1);

    auto push = view.content_item()->add<button>();
    push->text = "First";
    push->text = "Second";
    REQUIRE(adapter.tree_changes == 1);
    view.render(target);
    REQUIRE(adapter.tree_changes == 2);
    REQUIRE(find_named(adapter.last_tree, "Second"));
    view.render(target);
    REQUIRE(adapter.tree_changes == 2);

    auto& semantics = push->attached<accessible>();
    semantics.description = "Continues";
    REQUIRE(view.update_pending());
    view.render(target);
    REQUIRE(adapter.tree_changes == 3);

    push->force_active_focus();
    REQUIRE(adapter.focus_changes == std::vector<item*>{push.get()});

    view.set_accessibility_adapter(nullptr);
    REQUIRE(adapter.detachments == 1);
}

TEST_CASE("The web adapter maps roles and routes DOM actions to items")
{
    runtime host_runtime;
    scene view{200, 100};
    auto push = view.content_item()->add<button>();
    push->text = "Go";
    int clicks = 0;
    push->clicked += [&] { ++clicks; };
    detail::web_accessibility adapter{view};
    view.set_accessibility_adapter(&adapter);

    REQUIRE(std::string{detail::aria_role(accessible_role::check_box)} ==
            "checkbox");
    REQUIRE(
        std::string{detail::aria_role(accessible_role::static_text)}.empty());
    adapter.perform(1, static_cast<int>(accessible_action::press));
    REQUIRE(clicks == 1);
    adapter.perform(7, static_cast<int>(accessible_action::press));
    REQUIRE(clicks == 1);
    view.set_accessibility_adapter(nullptr);
}

namespace {

const accessible_node* find_role(const accessible_node& node,
                                 accessible_role role)
{
    if (node.role == role)
    {
        return &node;
    }
    for (const auto& child : node.children)
    {
        if (const auto* found = find_role(child, role))
        {
            return found;
        }
    }
    return nullptr;
}

accessible_node polished_tree(scene& view)
{
    view.content_item()->polish_tree();
    return view.accessibility_tree();
}

} // namespace

TEST_CASE("A table describes its rows and cells", "[accessibility]")
{
    runtime host;
    scene view{400, 200};
    trackable<vector_table_model<std::string>> model{2};
    for (int row = 0; row < 50; ++row)
    {
        model->append_row({"a" + std::to_string(row), "b"});
    }
    auto table = view.content_item()->add<table_view<std::string>>();
    table->width = 200;
    table->height = 90;
    table->set_delegate<rectangle>([](rectangle& cell, property<int>&,
                                      property<int>&,
                                      property<std::string>& data) {
        cell.implicit_width = 80;
        cell.implicit_height = 30;
        auto caption = cell.add<text>();
        caption->text = BIND_EQ(data);
    });
    table->set_model(model);
    auto tree = polished_tree(view);
    const auto* grid = find_role(tree, accessible_role::table);
    REQUIRE(grid);
    CHECK(grid->row_count == 50);
    CHECK(grid->column_count == 2);
    REQUIRE(grid->children.size() == 3);
    const auto& second = grid->children[1];
    CHECK(second.role == accessible_role::row);
    CHECK(second.row == 1);
    CHECK(second.depth == -1);
    CHECK(second.bounds == rect{0, 30, 160, 30});
    REQUIRE(second.children.size() == 2);
    const auto& cell = second.children[1];
    CHECK(cell.role == accessible_role::cell);
    CHECK(cell.row == 1);
    CHECK(cell.column == 1);
    CHECK(cell.bounds == rect{80, 30, 80, 30});
    CHECK(has_state(cell.states, accessible_state::selectable));
    CHECK_FALSE(has_state(cell.states, accessible_state::selected));
    REQUIRE(cell.children.size() == 1);
    CHECK(cell.children[0].name == "b");

    table->select({1, 0}, {1, 1});
    table->force_active_focus();
    table->current_row = 2;
    table->current_column = 0;
    tree = polished_tree(view);
    grid = find_role(tree, accessible_role::table);
    CHECK(has_state(grid->children[1].children[0].states,
                    accessible_state::selected));
    CHECK_FALSE(
        has_state(grid->children[1].states, accessible_state::selectable));
    CHECK(has_state(grid->children[2].children[0].states,
                    accessible_state::focused));

    table->selection_behavior = table_view_base::select_rows;
    table->select({1, 0}, {1, 0});
    tree = polished_tree(view);
    grid = find_role(tree, accessible_role::table);
    CHECK(has_state(grid->children[1].states, accessible_state::selected));
    CHECK(has_state(grid->children[0].states, accessible_state::selectable));
    CHECK_FALSE(
        has_state(grid->children[0].states, accessible_state::selected));
}

TEST_CASE("A press action on a cell acts like a click", "[accessibility]")
{
    runtime host;
    scene view{400, 200};
    trackable<vector_table_model<std::string>> model{1};
    model->append_row({"a"});
    model->append_row({"b"});
    auto table = view.content_item()->add<table_view<std::string>>();
    table->width = table->height = 100;
    table->set_delegate<text>(
        [](text& cell, property<int>&, property<int>&,
           property<std::string>& data) { cell.text = BIND_EQ(data); });
    table->set_model(model);
    table_cell clicked;
    table->cell_clicked += [&](table_cell cell) { clicked = cell; };
    const auto tree = polished_tree(view);
    const auto* grid = find_role(tree, accessible_role::table);
    REQUIRE(grid->children.size() == 2);
    const auto& cell = grid->children[1].children[0];
    CHECK(has_action(cell.actions, accessible_action::press));
    REQUIRE(view.perform_accessibility_action(*cell.source,
                                              accessible_action::press));
    CHECK(clicked == table_cell{1, 0});
    CHECK(*table->current_row == 1);
    CHECK(table->active_focus);
    CHECK_FALSE(view.perform_accessibility_action(*cell.source,
                                                  accessible_action::increase));
}

TEST_CASE("A tree describes levels and what can expand", "[accessibility]")
{
    runtime host;
    scene view{400, 300};
    trackable<vector_tree_model<std::string>> model{1};
    const auto folder = model->append(root_node, {"src"});
    model->append(folder, {"item.cpp"});
    model->append(root_node, {"README"});
    auto tree = view.content_item()->add<tree_view<std::string>>();
    tree->width = 200;
    tree->height = 200;
    tree->set_model(model);
    auto nodes = polished_tree(view);
    const auto* grid = find_role(nodes, accessible_role::tree);
    REQUIRE(grid);
    REQUIRE(grid->children.size() == 2);
    CHECK(grid->children[0].depth == 0);
    CHECK(has_state(grid->children[0].states, accessible_state::expandable));
    CHECK_FALSE(
        has_state(grid->children[0].states, accessible_state::expanded));
    CHECK_FALSE(
        has_state(grid->children[1].states, accessible_state::expandable));
    const auto& cell = grid->children[0].children[0];
    REQUIRE(cell.children.size() == 1);
    CHECK(cell.children[0].name == "src");
    REQUIRE(view.perform_accessibility_action(*cell.source,
                                              accessible_action::toggle));
    nodes = polished_tree(view);
    grid = find_role(nodes, accessible_role::tree);
    REQUIRE(grid->children.size() == 3);
    CHECK(has_state(grid->children[0].states, accessible_state::expanded));
    CHECK(grid->children[1].depth == 1);
}

TEST_CASE("Header views describe titles", "[accessibility]")
{
    runtime host;
    scene view{400, 300};
    trackable<vector_table_model<std::string>> model{2};
    model->append_row({"a", "b"});
    auto table = view.content_item()->add<table_view<std::string>>();
    table->width = table->height = 200;
    table->set_delegate<text>(
        [](text& cell, property<int>&, property<int>&,
           property<std::string>& data) { cell.text = BIND_EQ(data); });
    table->set_model(model);
    auto titles = view.content_item()->add<horizontal_header_view>();
    titles->width = 200;
    titles->labels = std::vector<std::string>{"Name", "Size"};
    titles->sync_view = table;
    auto numbers = view.content_item()->add<vertical_header_view>();
    numbers->height = 200;
    numbers->sync_view = table;
    polished_tree(view);
    const auto tree = polished_tree(view);
    const auto* title = find_role(tree, accessible_role::column_header);
    REQUIRE(title);
    CHECK(title->column == 0);
    REQUIRE(title->children.size() == 1);
    CHECK(title->children[0].name == "Name");
    const auto* number = find_role(tree, accessible_role::row_header);
    REQUIRE(number);
    CHECK(number->row == 0);
}

TEST_CASE("Value controls describe their range", "[accessibility]")
{
    runtime host;
    const auto range_of = [](const item& value) {
        return describe(value).range.value_or(accessible_range{-1, -1, -1});
    };
    trackable<slider> volume;
    volume->from = 10;
    volume->to = 0;
    volume->value = 4;
    CHECK(range_of(*volume) == accessible_range{0, 10, 4});
    trackable<dial> knob;
    CHECK(range_of(*knob) == accessible_range{0, 1, 0});
    trackable<spin_box> amount;
    amount->value = 7;
    CHECK(range_of(*amount) == accessible_range{0, 99, 7});
    trackable<double_spin_box> price;
    price->value = 1.25;
    CHECK(range_of(*price) == accessible_range{0, 99.99, 1.25});
    trackable<progress_bar> progress;
    progress->value = 0.5f;
    CHECK(range_of(*progress) == accessible_range{0, 1, 0.5});
    progress->indeterminate = true;
    CHECK_FALSE(describe(*progress).range);
    trackable<scroll_bar> bar;
    bar->size = 0.25f;
    CHECK(range_of(*bar) == accessible_range{0, 0.75, 0});
}

TEST_CASE("Controls tell what is not selected or expanded", "[accessibility]")
{
    runtime host;
    const auto has = [](const item& value, accessible_state state) {
        return has_state(describe(value).states, state);
    };
    trackable<tab_bar> tabs;
    auto first = tabs->add_tab("A");
    auto second = tabs->add_tab("B");
    CHECK(has(*first, accessible_state::selected));
    CHECK(has(*second, accessible_state::selectable));
    CHECK_FALSE(has(*second, accessible_state::selected));
    trackable<combo_box> box;
    CHECK(has(*box, accessible_state::expandable));
    CHECK_FALSE(has(*box, accessible_state::expanded));
    trackable<menu_bar> bar;
    bar->add_menu("File");
    CHECK(has(*bar->item_at(0), accessible_state::expandable));
    trackable<menu> context;
    auto plain = context->add_item("Cut");
    CHECK_FALSE(has(*plain, accessible_state::expandable));
    context->add<menu>();
    CHECK(has(*context->item_at(1), accessible_state::expandable));
}

TEST_CASE("The web adapter follows the current cell", "[accessibility]")
{
    runtime host;
    scene view{200, 200};
    trackable<vector_table_model<std::string>> model{2};
    model->append_row({"a", "b"});
    model->append_row({"c", "d"});
    auto table = view.content_item()->add<table_view<std::string>>();
    table->width = table->height = 200;
    table->set_delegate<text>(
        [](text& cell, property<int>&, property<int>&,
           property<std::string>& data) { cell.text = BIND_EQ(data); });
    table->set_model(model);
    detail::web_accessibility adapter{view};
    view.set_accessibility_adapter(&adapter);
    raster_target target{200, 200};
    table->force_active_focus();
    table->current_row = 0;
    table->current_column = 0;
    view.render(target);
    const int first = adapter.focused_node();
    REQUIRE(first > 0);
    key_event down;
    down.type = key_event_type::press;
    down.key = key_code::down;
    view.send_key_event(down);
    view.render(target);
    // Two cells with a text each, and the row in front of the next one.
    CHECK(adapter.focused_node() == first + 5);
    const auto before = adapter.published();
    table->select({0, 0}, {0, 0});
    REQUIRE(view.update_pending());
    view.render(target);
    CHECK(adapter.published() != before);
    CHECK(adapter.published().find("\"rowCount\":2,\"columnCount\":2") !=
          std::string::npos);
    CHECK(adapter.published().find("\"row\":1,\"column\":1") !=
          std::string::npos);
    view.set_accessibility_adapter(nullptr);
}

TEST_CASE("A list describes the rows in view", "[accessibility]")
{
    runtime host;
    scene view{200, 100};
    std::vector<std::string> names;
    for (int row = 0; row < 40; ++row)
    {
        names.push_back((row < 2 ? "a" : "b") + std::to_string(row));
    }
    trackable<vector_model<std::string>> model{names};
    auto list = view.content_item()->add<list_view<std::string>>();
    list->width = 200;
    list->height = 100;
    list->set_delegate<rectangle>(
        [](rectangle& row, property<int>&, property<std::string>& data) {
            row.implicit_height = 20;
            auto remove = row.add<button>();
            remove->text = BIND_EQ(data);
        });
    list->set_header<label>()->text = "Names";
    list->set_section<label>(
        [](const std::string& name) { return name.substr(0, 1); },
        [](label& it, property<std::string>& section) {
            it.text = BIND_EQ(section);
        });
    list->set_model(model);
    auto tree = polished_tree(view);
    const auto* node = find_role(tree, accessible_role::list);
    REQUIRE(node);
    CHECK(node->row_count == 40);
    CHECK(node->children.size() < 12);
    std::string order;
    for (const auto& child : node->children)
    {
        order += child.role == accessible_role::list_item
                     ? std::to_string(child.row)
                     : child.name;
        order += " ";
    }
    CHECK(order.substr(0, 14) == "Names a 0 1 b ");
    const auto* first = find_role(*node, accessible_role::list_item);
    REQUIRE(first->children.size() == 1);
    CHECK(first->children[0].role == accessible_role::button);
    CHECK(has_state(first->states, accessible_state::current));
    CHECK_FALSE(has_state(first->states, accessible_state::focused));

    list->force_active_focus();
    const auto second =
        std::ranges::find(node->children, 1, &accessible_node::row);
    REQUIRE(second != node->children.end());
    REQUIRE(view.perform_accessibility_action(*second->source,
                                              accessible_action::press));
    CHECK(*list->current_index == 1);
    tree = polished_tree(view);
    for (const auto& child : find_role(tree, accessible_role::list)->children)
    {
        CHECK(has_state(child.states, accessible_state::focused) ==
              (child.row == 1));
    }

    list->position_view_at_index(30, item_view_base::beginning);
    tree = polished_tree(view);
    first = find_role(*find_role(tree, accessible_role::list),
                      accessible_role::list_item);
    REQUIRE(first);
    CHECK(first->row >= 29);
}

TEST_CASE("A grid_view describes its rows in reading order", "[accessibility]")
{
    runtime host;
    scene view{100, 100};
    trackable<vector_model<std::string>> model{
        std::vector<std::string>{"a", "b", "c", "d", "e"}};
    auto grid = view.content_item()->add<grid_view<std::string>>();
    grid->width = grid->height = 100;
    grid->cell_width = grid->cell_height = 40;
    grid->set_delegate<text>(
        [](text& cell, property<int>&, property<std::string>& data) {
            cell.text = BIND_EQ(data);
        });
    grid->set_model(model);
    const auto tree = polished_tree(view);
    const auto* node = find_role(tree, accessible_role::list);
    REQUIRE(node);
    REQUIRE(node->children.size() == 5);
    for (int index = 0; index < 5; ++index)
    {
        CHECK(node->children[static_cast<std::size_t>(index)].row == index);
    }
}

TEST_CASE("An open combo_box describes its rows", "[accessibility]")
{
    runtime host;
    scene view{300, 200};
    auto box = view.content_item()->add<combo_box>();
    std::vector<std::string> names;
    for (int row = 0; row < 100; ++row)
    {
        names.push_back("row " + std::to_string(row));
    }
    box->model = names;
    CHECK_FALSE(find_role(view.accessibility_tree(), accessible_role::list));

    detail::web_accessibility adapter{view};
    view.set_accessibility_adapter(&adapter);
    raster_target target{300, 200};
    box->force_active_focus();
    box->popup_open = true;
    host.advance(std::chrono::seconds{1});
    view.render(target);
    const auto tree = view.accessibility_tree();
    const auto* list = find_role(tree, accessible_role::list);
    REQUIRE(list);
    CHECK(list->row_count == 100);
    REQUIRE(list->children.size() > 2);
    CHECK(list->children.size() < 10);
    CHECK(list->children[1].name == "row 1");
    CHECK(has_state(list->children[0].states, accessible_state::selected));
    CHECK(has_state(list->children[1].states, accessible_state::selectable));
    CHECK_FALSE(
        has_state(list->children[1].states, accessible_state::selected));
    CHECK(list->children[1].bounds.y ==
          list->children[0].bounds.y + list->children[0].bounds.height);
    CHECK(adapter.published().find("\"role\":\"listbox\"") !=
          std::string::npos);
    const int first = adapter.focused_node();
    REQUIRE(first > 0);

    key_event down;
    down.type = key_event_type::press;
    down.key = key_code::down;
    view.send_key_event(down);
    view.render(target);
    CHECK(adapter.focused_node() == first + 1);

    std::vector<int> activated;
    box->activated += [&](int index) { activated.push_back(index); };
    adapter.perform(first + 2, static_cast<int>(accessible_action::press));
    CHECK(activated == std::vector<int>{2});
    CHECK(*box->current_index == 2);
    CHECK_FALSE(box->popup_open);
    view.set_accessibility_adapter(nullptr);
}
