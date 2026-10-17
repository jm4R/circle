#include <circle/focus_scope.hpp>
#include <circle/item.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <vector>

using namespace circle;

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
