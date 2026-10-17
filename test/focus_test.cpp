#include <circle/controls/button.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/focus_scope.hpp>
#include <circle/item.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <vector>

using namespace circle;

namespace {

bool press_tab(scene& view, key_modifiers modifiers = key_modifiers::none)
{
    key_event key{key_code::tab};
    key.modifiers = modifiers;
    view.send_key_event(key);
    return key.accepted;
}

} // namespace

TEST_CASE("Requested focus is exclusive while active focus follows the scene")
{
    runtime host_runtime;
    scene view{200, 100};
    auto first = view.content_item->add<item>();
    auto second = view.content_item->add<item>();
    std::vector<bool> first_changes;
    first->active_focus.value_changed() +=
        [&](bool value) { first_changes.push_back(value); };

    first->focus = true;
    REQUIRE(*first->active_focus);
    REQUIRE(view.active_focus_item() == first.get());

    second->focus = true;
    REQUIRE_FALSE(*first->focus);
    REQUIRE_FALSE(*first->active_focus);
    REQUIRE(*second->active_focus);
    REQUIRE(first_changes == std::vector<bool>{true, false});

    second->focus = false;
    REQUIRE_FALSE(view.active_focus_item());
    REQUIRE_FALSE(*second->active_focus);
}

TEST_CASE("Focus scopes remember requested focus while inactive")
{
    runtime host_runtime;
    scene view{200, 100};
    auto scope = view.content_item->add<focus_scope>();
    auto inner = scope->add<item>();
    auto outside = view.content_item->add<item>();

    inner->focus = true;
    REQUIRE(*inner->focus);
    REQUIRE_FALSE(*inner->active_focus);
    REQUIRE(scope->scoped_focus_item() == inner.get());
    REQUIRE_FALSE(view.active_focus_item());

    scope->focus = true;
    REQUIRE(view.active_focus_item() == inner.get());
    REQUIRE(*scope->active_focus);
    REQUIRE(*inner->active_focus);

    outside->focus = true;
    REQUIRE_FALSE(*scope->focus);
    REQUIRE(*inner->focus);
    REQUIRE_FALSE(*scope->active_focus);
    REQUIRE_FALSE(*inner->active_focus);

    scope->focus = true;
    REQUIRE(view.active_focus_item() == inner.get());

    inner->focus = false;
    REQUIRE(view.active_focus_item() == scope.get());
    REQUIRE(*scope->active_focus);
}

TEST_CASE("Forced active focus requests focus in every enclosing scope")
{
    runtime host_runtime;
    scene view{200, 100};
    auto outer = view.content_item->add<focus_scope>();
    auto middle = outer->add<focus_scope>();
    auto target = middle->add<item>();
    auto sibling = outer->add<item>();
    sibling->focus = true;

    target->force_active_focus(focus_reason::shortcut);

    REQUIRE(view.active_focus_item() == target.get());
    REQUIRE(*outer->focus);
    REQUIRE(*middle->focus);
    REQUIRE_FALSE(*sibling->focus);
    REQUIRE(*outer->active_focus);
    REQUIRE(*middle->active_focus);
}

TEST_CASE("Attached subtrees adopt requested focus unless the scope has one")
{
    runtime host_runtime;
    scene view{200, 100};
    auto incoming = make_ptr<item>();
    auto requested = incoming->add<item>();
    requested->focus = true;
    REQUIRE(incoming->scoped_focus_item() == requested.get());

    view.content_item->add(incoming);
    REQUIRE(view.active_focus_item() == requested.get());
    REQUIRE(*requested->active_focus);

    auto late = make_ptr<item>();
    late->focus = true;
    view.content_item->add(late);
    REQUIRE_FALSE(*late->focus);
    REQUIRE(view.active_focus_item() == requested.get());
}

TEST_CASE("Leaving the scene keeps requested focus but drops active focus")
{
    runtime host_runtime;
    scene view{200, 100};
    auto holder = make_ptr<item>();
    view.content_item->add(holder);
    auto target = holder->add<item>();
    target->focus = true;
    REQUIRE(*target->active_focus);

    auto detached = make_ptr<item>();
    detached->add(target);
    REQUIRE(*target->focus);
    REQUIRE_FALSE(*target->active_focus);
    REQUIRE_FALSE(view.active_focus_item());

    holder->add(target);
    REQUIRE(*target->active_focus);
}

TEST_CASE("Hidden, disabled and destroyed items yield active focus")
{
    runtime host_runtime;
    scene view{200, 100};
    auto scope = view.content_item->add<focus_scope>();
    auto target = make_ptr<item>();
    scope->add(target);
    target->force_active_focus();

    target->visible = false;
    REQUIRE(*target->focus);
    REQUIRE_FALSE(*target->active_focus);
    REQUIRE(view.active_focus_item() == scope.get());

    target->visible = true;
    target->force_active_focus();
    scope->enabled = false;
    REQUIRE_FALSE(*target->active_focus);
    REQUIRE_FALSE(view.active_focus_item());

    scope->enabled = true;
    target->force_active_focus();
    REQUIRE(*scope->active_focus);
    target = {};
    REQUIRE(view.active_focus_item() == scope.get());
    REQUIRE_FALSE(scope->scoped_focus_item());
}

TEST_CASE("Tab traversal follows tree order and skips unavailable items")
{
    runtime host_runtime;
    scene view{400, 300};
    auto first = view.content_item->add<button>();
    auto group = view.content_item->add<item>();
    auto nested = group->add<button>();
    auto hidden = view.content_item->add<button>();
    hidden->visible = false;
    auto disabled = view.content_item->add<button>();
    disabled->enabled = false;
    auto plain = view.content_item->add<item>();
    auto last = view.content_item->add<text_field>();

    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == first.get());
    REQUIRE(first->focus_reason == focus_reason::tab);
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == nested.get());
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == last.get());
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == first.get());

    REQUIRE(press_tab(view, key_modifiers::left_shift));
    REQUIRE(view.active_focus_item() == last.get());
    REQUIRE(last->focus_reason == focus_reason::backtab);

    plain->active_focus_on_tab = true;
    REQUIRE(press_tab(view, key_modifiers::left_shift));
    REQUIRE(view.active_focus_item() == plain.get());

    auto inserted = make_ptr<button>();
    group->add(inserted);
    REQUIRE(nested->next_item_in_focus_chain() == inserted.get());
    REQUIRE(inserted->next_item_in_focus_chain(false) == nested.get());
}

TEST_CASE("Tab traversal stays inside an open popup")
{
    runtime host_runtime;
    scene view{400, 300};
    auto outside = view.content_item->add<button>();
    auto closed = view.content_item->add<popup>();
    closed->add<button>();
    auto dialog = view.content_item->add<popup>();
    auto inside_first = dialog->add<button>();
    auto inside_second = dialog->add<button>();

    outside->force_active_focus();
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == outside.get());

    dialog->open();
    inside_first->force_active_focus();
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == inside_second.get());
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == inside_first.get());

    dialog->close();
    REQUIRE(view.active_focus_item() == outside.get());
}

TEST_CASE("Editors keep Tab while Shift+Tab and Ctrl+Tab move focus")
{
    runtime host_runtime;
    scene view{400, 300};
    auto before = view.content_item->add<button>();
    auto editor = view.content_item->add<text_area>();
    auto after = view.content_item->add<button>();
    editor->force_active_focus();

    REQUIRE(press_tab(view));
    REQUIRE(editor->text == "\t");
    REQUIRE(view.active_focus_item() == editor.get());

    REQUIRE(press_tab(view, key_modifiers::left_control));
    REQUIRE(view.active_focus_item() == after.get());

    editor->force_active_focus();
    REQUIRE(press_tab(view, key_modifiers::left_shift));
    REQUIRE(view.active_focus_item() == before.get());
    REQUIRE(editor->text == "\t");
}

TEST_CASE("Focus policy controls tab stops and click focus")
{
    runtime host_runtime;
    scene view{400, 300};
    auto spin = view.content_item->add<spin_box>();
    auto group = view.content_item->add<group_box>();
    auto target = view.content_item->add<button>();

    REQUIRE_FALSE(*group->active_focus_on_tab);
    REQUIRE(*target->active_focus_on_tab);
    REQUIRE(view.move_focus());
    REQUIRE(*spin->active_focus);
    REQUIRE(spin->scoped_focus_item());
    REQUIRE(view.active_focus_item() == spin->scoped_focus_item().get());
    REQUIRE(view.move_focus());
    REQUIRE(view.active_focus_item() == target.get());

    target->focus_policy = focus_policy::click_focus;
    REQUIRE_FALSE(*target->active_focus_on_tab);
    REQUIRE(view.move_focus());
    REQUIRE(*spin->active_focus);

    target->focus_policy = focus_policy::no_focus;
    target->focus = false;
    view.move_focus(false);
    REQUIRE_FALSE(*target->active_focus);
}
