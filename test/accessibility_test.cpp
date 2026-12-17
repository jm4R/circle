#include "private/web_accessibility.hpp"

#include <circle/accessibility.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/controls/slider.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>

#include <catch2/catch.hpp>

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
