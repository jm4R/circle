#include <catch2/catch.hpp>

#include <circle/all.hpp>

#include <map>
#include <random>
#include <string>
#include <vector>

using namespace circle;

// The expansion rules were measured with Qt Quick 6.10.

namespace {

using texts = std::vector<std::string>;

struct fixture
{
    runtime host_runtime;
    scene host{host_runtime, 400, 400};
    trackable<vector_tree_model<std::string>> model{2};
    std::map<std::string, tree_node> nodes;
    tracking_ptr<tree_view<std::string>> view{
        host.content_item()->add<tree_view<std::string>>()};
    std::string events;

    fixture()
    {
        add("", "A");
        add("A", "A1");
        add("A1", "A1a");
        add("A1", "A1b");
        add("A", "A2");
        add("", "B");
        add("", "C");
        add("C", "C1");
        view->width = 300;
        view->height = 380;
        view->set_model(model);
        view->expanded +=
            [this](int row) { events += "e" + std::to_string(row) + " "; };
        view->collapsed +=
            [this](int row) { events += "c" + std::to_string(row) + " "; };
    }

    void add(const std::string& parent, const std::string& name)
    {
        nodes[name] = model->append(
            parent.empty() ? root_node : nodes.at(parent), {name, "x"});
    }
    // Name, depth and arrow of each row, as the delegates show them.
    std::string shown()
    {
        std::string result;
        for (int row = 0; row < *view->rows; ++row)
        {
            const auto cell = static_pointer_cast<tree_view_delegate>(
                view->item_at_cell({row, 0}));
            REQUIRE(cell);
            result +=
                (row ? " " : "") + *cell->text + std::to_string(*cell->depth) +
                (*cell->has_children ? (*cell->expanded ? "-" : "+") : "");
        }
        return result;
    }
    void key(key_code code)
    {
        key_event event{code};
        host.send_key_event(event);
    }
    void click(float x, float y, std::uint8_t count = 1)
    {
        pointer_event event;
        event.type = pointer_event_type::press;
        event.position = {x, y};
        event.button = mouse_button::left;
        event.click_count = count;
        host.send_pointer_event(event);
        event.type = pointer_event_type::release;
        host.send_pointer_event(event);
    }
    std::string take_events() { return std::exchange(events, {}); }
};

} // namespace

TEST_CASE("tree_view expands and collapses rows")
{
    fixture test;
    auto& view = *test.view;
    REQUIRE(test.shown() == "A0+ B0 C0+");
    view.expand(0);
    REQUIRE(test.shown() == "A0- A11+ A21 B0 C0+");
    view.expand(1);
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 A21 B0 C0+");
    REQUIRE(view.depth(2) == 2);
    REQUIRE(view.is_expanded(1));
    // The rows below keep their state.
    view.collapse(0);
    REQUIRE(test.shown() == "A0+ B0 C0+");
    view.expand(0);
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 A21 B0 C0+");
    view.collapse_recursively(0);
    view.expand(0);
    REQUIRE(test.shown() == "A0- A11+ A21 B0 C0+");
    REQUIRE(test.take_events() == "e0 e1 c0 e0 c0 e0 ");
    view.expand(3);
    view.expand(99);
    view.collapse(3);
    REQUIRE(test.take_events().empty());
    view.toggle_expanded(4);
    REQUIRE(test.shown() == "A0- A11+ A21 B0 C0- C11");
}

TEST_CASE("tree_view expands and collapses recursively")
{
    fixture test;
    auto& view = *test.view;
    view.expand_recursively(0, 1);
    REQUIRE(test.shown() == "A0- A11+ A21 B0 C0+");
    view.expand_recursively(0);
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 A21 B0 C0+");
    view.collapse_recursively();
    REQUIRE(test.shown() == "A0+ B0 C0+");
    view.expand_recursively(-1, 1);
    REQUIRE(test.shown() == "A0- A11+ A21 B0 C0- C11");
    view.expand_recursively();
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 A21 B0 C0- C11");
    REQUIRE(test.take_events() == "e0 e0 c-1 e-1 e-1 ");
    view.collapse_recursively();
    view.expand_to(test.nodes.at("A1b"));
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 A21 B0 C0+");
    REQUIRE(view.row_of(test.nodes.at("A1b")) == 3);
    REQUIRE(view.node_at(3) == test.nodes.at("A1b"));
    REQUIRE(view.row_of(test.nodes.at("C1")) == -1);
}

TEST_CASE("tree_view follows changes of the model")
{
    fixture test;
    auto& view = *test.view;
    auto& model = *test.model;
    view.expand_recursively(0);
    model.insert(test.nodes.at("A"), 1, {"new", ""});
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 new1 A21 B0 C0+");
    model.insert(root_node, 0, {"top", ""});
    REQUIRE(test.shown() == "top0 A0- A11- A1a2 A1b2 new1 A21 B0 C0+");
    test.add("B", "B1");
    REQUIRE(test.shown() == "top0 A0- A11- A1a2 A1b2 new1 A21 B0+ C0+");
    test.add("C", "C2");
    model.remove(test.nodes.at("A1"));
    REQUIRE(test.shown() == "top0 A0- new1 A21 B0+ C0+");
    model.remove(test.nodes.at("B1"));
    REQUIRE(test.shown() == "top0 A0- new1 A21 B0 C0+");
    model.set(test.nodes.at("A2"), 0, "renamed");
    REQUIRE(test.shown() == "top0 A0- new1 renamed1 B0 C0+");
    // A node below a collapsed one changes nothing in view.
    model.set(test.nodes.at("C1"), 0, "hidden");
    view.expand(5);
    REQUIRE(test.shown() == "top0 A0- new1 renamed1 B0 C0- hidden1 C21");
    model.clear();
    REQUIRE(*view.rows == 0);
    model.append(root_node, {"again", ""});
    REQUIRE(test.shown() == "again0");
}

TEST_CASE("tree_view matches a tree rebuilt after random changes")
{
    std::mt19937 random{11};
    const auto pick = [&](std::size_t size) {
        return std::uniform_int_distribution<std::size_t>{0, size - 1}(random);
    };
    runtime host_runtime;
    trackable<vector_tree_model<std::string>> model{1};
    trackable<detail::flat_tree_model<std::string>> lines{
        tracking_ptr<tree_model<std::string>>{model}};
    // Follows only the signals, like a view.
    std::vector<tree_node> mirror;
    const auto copy = [&](int first, int count) {
        for (int row = first; row < first + count; ++row)
        {
            mirror.insert(mirror.begin() + row, lines->node_at(row));
        }
    };
    lines->rows_inserted += copy;
    lines->rows_removed += [&](int first, int count) {
        mirror.erase(mirror.begin() + first, mirror.begin() + first + count);
    };
    std::vector<tree_node> nodes{root_node};
    for (int step = 0; step < 1500; ++step)
    {
        const auto node = nodes[pick(nodes.size())];
        const int row = lines->row_of(node);
        switch (pick(5))
        {
        case 0:
        case 1:
            nodes.push_back(model->insert(
                node, static_cast<int>(pick(model->child_count(node) + 1)),
                {std::to_string(step)}));
            break;
        case 2:
            if (node != root_node && pick(3) == 0)
            {
                std::vector<tree_node> doomed{node};
                for (std::size_t at = 0; at < doomed.size(); ++at)
                {
                    for (int k = 0; k < model->child_count(doomed[at]); ++k)
                    {
                        doomed.push_back(model->child(doomed[at], k));
                    }
                }
                model->remove(node);
                std::erase_if(nodes, [&](tree_node gone) {
                    return std::ranges::find(doomed, gone) != doomed.end();
                });
            }
            break;
        case 3:
            if (row >= 0 && lines->has_children(row))
            {
                lines->expand(row, static_cast<int>(pick(3)) + 1);
            }
            break;
        default:
            if (row >= 0)
            {
                lines->collapse(row, pick(2) == 0);
            }
        }
        std::vector<tree_node> expected;
        std::vector<tree_node> pending;
        const auto push = [&](tree_node parent) {
            for (int k = model->child_count(parent); k > 0; --k)
            {
                pending.push_back(model->child(parent, k - 1));
            }
        };
        push(root_node);
        while (!pending.empty())
        {
            const auto next = pending.back();
            pending.pop_back();
            expected.push_back(next);
            const int at = lines->row_of(next);
            REQUIRE(at == static_cast<int>(expected.size()) - 1);
            REQUIRE(lines->has_children(at) == (model->child_count(next) > 0));
            if (lines->is_expanded(at))
            {
                push(next);
            }
        }
        REQUIRE(lines->rows() == static_cast<int>(expected.size()));
        REQUIRE(mirror == expected);
    }
}

TEST_CASE("tree_view expands with keys and clicks")
{
    fixture test;
    auto& view = *test.view;
    view.force_active_focus();
    test.key(key_code::down);
    REQUIRE(*view.current_row == 0);
    test.key(key_code::right);
    REQUIRE(test.shown() == "A0- A11+ A21 B0 C0+");
    test.key(key_code::right);
    REQUIRE(*view.current_row == 0);
    REQUIRE(*view.current_column == 0);
    test.key(key_code::down);
    test.key(key_code::right);
    test.key(key_code::down);
    REQUIRE(*view.current_row == 2);

    // The arrow of the first row.
    const unit height = view.row_height(0);
    test.click(14, height / 2);
    REQUIRE(test.shown() == "A0+ B0 C0+");
    REQUIRE(*view.current_row == 0);
    test.click(14, height / 2);
    REQUIRE(test.shown() == "A0- A11- A1a2 A1b2 A21 B0 C0+");
    // The arrow of A1 is one level further in.
    test.click(14, height * 1.5f);
    REQUIRE(*view.current_row == 1);
    REQUIRE(view.is_expanded(1));
    test.click(34, height * 1.5f);
    REQUIRE_FALSE(view.is_expanded(1));
    test.key(key_code::left);
    REQUIRE(*view.current_row == 1);

    test.click(60, height / 2);
    test.click(60, height / 2, 2);
    REQUIRE(test.shown() == "A0+ B0 C0+");
}

TEST_CASE("tree_view keeps the current node when others expand")
{
    fixture test;
    auto& view = *test.view;
    view.current_row = 2;
    view.current_column = 0;
    view.expand(0);
    REQUIRE(*view.current_row == 4);
    view.expand_recursively();
    REQUIRE(view.node_at(*view.current_row) == test.nodes.at("C"));
    view.current_row = view.row_of(test.nodes.at("A1b"));
    view.collapse_recursively();
    REQUIRE(*view.current_row == 0);
}

TEST_CASE("tree_view works with its own delegates and a header")
{
    runtime host_runtime;
    scene host{host_runtime, 400, 400};
    trackable<vector_tree_model<int>> model{2};
    const auto top = model->append(root_node, {1, 2});
    model->append(top, {3, 4});
    auto view = host.content_item()->add<tree_view<int>>();
    view->width = view->height = 200;
    view->table_view<tree_item<int>>::set_delegate<label>(
        [](label& it, property<int>&, property<int>&,
           property<tree_item<int>>& data) {
            it.text = BIND((data, shown), std::to_string(shown.value) + "/" +
                                              std::to_string(shown.depth));
        });
    view->set_model(model);
    auto titles = host.content_item()->add<horizontal_header_view>();
    titles->sync_view = view;
    view->expand(0);
    REQUIRE(*static_pointer_cast<label>(view->item_at_cell({1, 1}))->text ==
            "4/1");
    REQUIRE(*titles->columns == 2);
    view->set_model(nullptr);
    REQUIRE(*view->rows == 0);
}

TEST_CASE("expanding a tree widens its columns")
{
    fixture test;
    auto& view = *test.view;
    const unit narrow = view.column_width(0);
    view.expand_recursively(0);
    const unit wide = view.column_width(0);
    REQUIRE(wide >= narrow + 40);
    REQUIRE(wide >= *view.item_at_cell({2, 0})->implicit_width);
    view.collapse(0);
    REQUIRE(view.column_width(0) == wide);
    view.set_column_width(0, 30);
    view.expand(0);
    REQUIRE(view.column_width(0) == 30);
}
