#include <circle/accessibility.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/popup.hpp>
#include <circle/controls/spin_box.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/focus_scope.hpp>
#include <circle/item.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <string>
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
    auto first = view.content_item()->add<item>();
    auto second = view.content_item()->add<item>();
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
    auto scope = view.content_item()->add<focus_scope>();
    auto inner = scope->add<item>();
    auto outside = view.content_item()->add<item>();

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
    auto outer = view.content_item()->add<focus_scope>();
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

    view.content_item()->add(incoming);
    REQUIRE(view.active_focus_item() == requested.get());
    REQUIRE(*requested->active_focus);

    auto late = make_ptr<item>();
    late->focus = true;
    view.content_item()->add(late);
    REQUIRE_FALSE(*late->focus);
    REQUIRE(view.active_focus_item() == requested.get());
}

TEST_CASE("Leaving the scene keeps requested focus but drops active focus")
{
    runtime host_runtime;
    scene view{200, 100};
    auto holder = make_ptr<item>();
    view.content_item()->add(holder);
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
    auto scope = view.content_item()->add<focus_scope>();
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
    auto first = view.content_item()->add<button>();
    auto group = view.content_item()->add<item>();
    auto nested = group->add<button>();
    auto hidden = view.content_item()->add<button>();
    hidden->visible = false;
    auto disabled = view.content_item()->add<button>();
    disabled->enabled = false;
    auto plain = view.content_item()->add<item>();
    auto last = view.content_item()->add<text_field>();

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
    auto outside = view.content_item()->add<button>();
    auto closed = view.content_item()->add<popup>();
    closed->add<button>();
    auto dialog = view.content_item()->add<popup>();
    auto inside_first = dialog->add<button>();
    auto inside_second = dialog->add<button>();

    outside->force_active_focus();
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == outside.get());

    dialog->focus = true;
    dialog->open();
    inside_first->force_active_focus();
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == inside_second.get());
    REQUIRE(press_tab(view));
    REQUIRE(view.active_focus_item() == inside_first.get());

    dialog->close();
    REQUIRE(view.active_focus_item() == outside.get());
}

TEST_CASE("Editors keep Tab while Shift+Tab moves focus and Ctrl+Tab does not")
{
    runtime host_runtime;
    scene view{400, 300};
    auto before = view.content_item()->add<button>();
    auto editor = view.content_item()->add<text_area>();
    auto after = view.content_item()->add<button>();
    editor->force_active_focus();

    REQUIRE(press_tab(view));
    REQUIRE(editor->text == "\t");
    REQUIRE(view.active_focus_item() == editor.get());

    REQUIRE_FALSE(press_tab(view, key_modifiers::left_control));
    REQUIRE_FALSE(press_tab(view, key_modifiers::left_control |
                                      key_modifiers::left_shift));
    REQUIRE(view.active_focus_item() == editor.get());
    REQUIRE(editor->text == "\t");

    after->force_active_focus();
    REQUIRE_FALSE(press_tab(view, key_modifiers::right_control));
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
    auto spin = view.content_item()->add<spin_box>();
    auto group = view.content_item()->add<group_box>();
    auto target = view.content_item()->add<button>();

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

TEST_CASE("Visual focus follows keyboard focus reasons only")
{
    runtime host_runtime;
    scene view{400, 300};
    auto first = view.content_item()->add<button>();
    auto second = view.content_item()->add<button>();
    first->force_active_focus(focus_reason::mouse);
    REQUIRE(*first->active_focus);
    REQUIRE_FALSE(*first->visual_focus);
    REQUIRE(press_tab(view));
    REQUIRE(*second->visual_focus);
    second->force_active_focus(focus_reason::mouse);
    REQUIRE_FALSE(*second->visual_focus);
    first->force_active_focus(focus_reason::shortcut);
    REQUIRE(*first->visual_focus);
}

TEST_CASE("Alt mnemonics accept non-ASCII letters like Qt")
{
    runtime host_runtime;
    scene view{400, 300};
    auto turtle = view.content_item()->add<button>();
    turtle->text = "&\xc5\xbb\xc3\xb3\xc5\x82w";
    int turtles = 0;
    turtle->clicked += [&] { ++turtles; };
    key_event ev{static_cast<key_code>(0x17c)};
    ev.modifiers = key_modifiers::left_alt;
    view.send_key_event(ev);
    REQUIRE(ev.accepted);
    REQUIRE(turtles == 1);
    key_event other{static_cast<key_code>(0x17a)};
    other.modifiers = key_modifiers::left_alt;
    view.send_key_event(other);
    REQUIRE_FALSE(other.accepted);
    REQUIRE(turtles == 1);
}

TEST_CASE("Mnemonic markup handles ampersand runs, a trailing ampersand and "
          "non-alphanumeric characters like Qt")
{
    runtime host_runtime;
    scene view{400, 300};
    std::vector<std::string> activated;
    const auto add_button = [&](const std::string& text) {
        auto result = view.content_item()->add<button>();
        result->text = text;
        result->clicked += [&activated, text] { activated.push_back(text); };
        return result;
    };
    add_button("trail&");
    add_button("a&&&b");
    add_button("&&&&");
    add_button("A & B");
    add_button("a&-b");
    add_button("&&x");
    const auto press_alt = [&](std::uint32_t key) {
        key_event ev{static_cast<key_code>(key)};
        ev.modifiers = key_modifiers::left_alt;
        view.send_key_event(ev);
        return ev.accepted;
    };

    const auto tree = view.accessibility_tree();
    REQUIRE(tree.children[0].name == "trail");
    REQUIRE(tree.children[1].name == "a&&b");
    REQUIRE(tree.children[2].name == "&&&");
    REQUIRE(tree.children[3].name == "A  B");
    REQUIRE(tree.children[4].name == "a-b");
    REQUIRE(tree.children[5].name == "&x");

    REQUIRE(press_alt(' '));
    REQUIRE(press_alt('-'));
    REQUIRE(press_alt('b'));
    REQUIRE_FALSE(press_alt('x'));
    REQUIRE_FALSE(press_alt('t'));
    REQUIRE(activated == std::vector<std::string>{"A & B", "a&-b", "a&&&b"});
}

TEST_CASE("Alt mnemonics activate unique matches and cycle ambiguous ones")
{
    runtime host_runtime;
    scene view{400, 300};
    auto save = view.content_item()->add<button>();
    save->text = "&Save";
    auto first = view.content_item()->add<check_box>();
    first->text = "&Bold";
    auto second = view.content_item()->add<check_box>();
    second->text = "&Black && white";
    int saves = 0;
    save->clicked += [&] { ++saves; };
    const auto press_alt = [&](key_code key) {
        key_event ev{key};
        ev.modifiers = key_modifiers::left_alt;
        view.send_key_event(ev);
        return ev.accepted;
    };

    REQUIRE(press_alt(key_code::s));
    REQUIRE(saves == 1);
    REQUIRE(*save->visual_focus);
    REQUIRE(save->focus_reason == focus_reason::shortcut);

    REQUIRE(press_alt(key_code::b));
    REQUIRE(view.active_focus_item() == first.get());
    REQUIRE_FALSE(*first->checked);
    REQUIRE(press_alt(key_code::b));
    REQUIRE(view.active_focus_item() == second.get());
    REQUIRE_FALSE(press_alt(key_code::x));

    key_event plain{key_code::s};
    view.send_key_event(plain);
    REQUIRE(saves == 1);

    REQUIRE(view.accessibility_tree().children[0].name == "Save");
    REQUIRE(view.accessibility_tree().children[2].name == "Black & white");
}

TEST_CASE("Dialogs, menus and editors work without a pointer")
{
    runtime host_runtime;
    scene view{400, 300};
    const auto press = [&](key_code key,
                           key_modifiers modifiers = key_modifiers::none) {
        key_event ev{key};
        ev.modifiers = modifiers;
        view.send_key_event(ev);
        key_event release{key};
        release.type = key_event_type::release;
        release.modifiers = modifiers;
        view.send_key_event(release);
        return ev.accepted;
    };

    auto confirm = view.content_item()->add<dialog>();
    confirm->standard_buttons = dialog::ok | dialog::cancel;
    int rejected = 0;
    confirm->rejected += [&] { ++rejected; };
    confirm->open();
    REQUIRE(*confirm->active_focus);
    REQUIRE(press(key_code::escape));
    REQUIRE(rejected == 1);
    REQUIRE(confirm->result == dialog::rejected_result);

    auto actions = view.content_item()->add<menu>();
    auto copy = actions->add_item("&Copy");
    auto paste = actions->add_item("&Paste");
    int pasted = 0;
    int copied = 0;
    copy->triggered += [&] { ++copied; };
    paste->triggered += [&] { ++pasted; };
    actions->open();
    REQUIRE(press(key_code::p));
    REQUIRE(pasted == 1);
    REQUIRE_FALSE(*actions->opened);
    actions->open();
    REQUIRE(press(key_code::down));
    press(key_code::return_key);
    REQUIRE(pasted + copied == 2);

    auto field = view.content_item()->add<text_field>();
    field->text = "editable";
    field->force_active_focus(focus_reason::tab);
    REQUIRE(press(key_code::f10, key_modifiers::left_shift));
    auto* overlay_menu =
        dynamic_cast<menu*>(detail::popup_of(view.active_focus_item().get()));
    REQUIRE(overlay_menu);
    REQUIRE(*overlay_menu->opened);
    REQUIRE(press(key_code::escape));
    REQUIRE(*field->active_focus);
}

TEST_CASE("Destroying an ancestor returns focus to the enclosing scope")
{
    runtime host_runtime;
    scene view{200, 100};
    auto scope = view.content_item()->add<focus_scope>();
    auto branch = make_ptr<item>();
    auto leaf = make_ptr<item>();
    scope->add(branch);
    branch->add(leaf);
    leaf->force_active_focus();
    REQUIRE(view.active_focus_item() == leaf);
    branch.reset();
    CHECK(view.active_focus_item() == scope);
    CHECK_FALSE(*leaf->active_focus);
}
