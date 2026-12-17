#include <catch2/catch.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/item.hpp>
#include <circle/pointer_handler.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <concepts>
#include <utility>

using namespace circle;

static_assert(
    std::same_as<decltype(std::declval<item&>().parent()), const item_ptr&>);
static_assert(std::same_as<decltype(std::declval<pointer_handler&>().parent()),
                           const item_ptr&>);
static_assert(std::same_as<decltype(std::declval<item&>().children()),
                           const std::vector<item_ptr>&>);
static_assert(std::same_as<decltype(std::declval<scene&>().content_item()),
                           const ptr<scene_content_item>&>);
static_assert(std::same_as<decltype(std::declval<scene&>().overlay()),
                           const ptr<scene_content_item>&>);
static_assert(std::same_as<decltype(std::declval<tool_bar&>().content_item()),
                           const ptr<item>&>);
static_assert(std::same_as<decltype(std::declval<group_box&>().content_item()),
                           const ptr<item>&>);

TEST_CASE(
    "A parent reference follows reparenting while a binding keeps its source",
    "[ownership][ptr-lifetime]")
{
    auto first = make_ptr<item>();
    auto second = make_ptr<item>();
    auto child = first->add<item>();
    const auto& parent = child->parent();
    parent->width = 100;
    child->width = BIND_EQ(child->parent()->width);
    property<bool> parent_visible = BIND((child->parent(), p), *p.visible);
    REQUIRE(*child->width == 100);
    REQUIRE(parent_visible.has_provider());

    second->add(child);
    REQUIRE(parent == second);
    REQUIRE(first->children().empty());
    REQUIRE(second->children().size() == 1);
    REQUIRE(second->children().front() == child);
    second->width = 200;
    REQUIRE(*child->width == 100);
    first->width = 150;
    REQUIRE(*child->width == 150);
    first.reset();
    REQUIRE(child);
    REQUIRE_FALSE(parent_visible.has_provider());
    REQUIRE_FALSE(child->width.has_provider());
    child->width = BIND_EQ(child->parent()->width);
    REQUIRE(*child->width == 200);
}

TEST_CASE("Replacing a same-type owning pointer invalidates observers before "
          "destruction",
          "[ownership][ptr-lifetime]")
{
    auto owner = make_ptr<int>(7);
    tracking_ptr<int> previous = owner;
    int notifications = 0, observed = 0;
    owner.before_destroyed() += [&] {
        ++notifications;
        observed = *owner;
    };
    auto next = make_ptr<int>(9);
    tracking_ptr<int> replacement = next;
    owner = std::move(next);
    CHECK_FALSE(previous);
    CHECK(notifications == 1);
    CHECK(observed == 7);
    CHECK_FALSE(next);
    CHECK(replacement);
    CHECK(*owner == 9);
    owner.reset();
    CHECK_FALSE(replacement);
}
TEST_CASE("Self-moving an owning pointer preserves its object and observers",
          "[ownership][ptr-lifetime]")
{
    auto owner = make_ptr<int>(7);
    tracking_ptr<int> previous = owner;
    int notifications = 0;
    owner.before_destroyed() += [&] { ++notifications; };
    auto* same = &owner;
    owner = std::move(*same);
    REQUIRE(owner);
    CHECK(previous);
    CHECK(*owner == 7);
    CHECK(notifications == 0);
    owner.reset();
    CHECK_FALSE(previous);
    CHECK(notifications == 1);
}
TEST_CASE(
    "Replacing a visual owning pointer removes the old child before polish",
    "[ownership][ptr-lifetime]")
{
    runtime host;
    scene view{200, 100};
    auto owner = make_ptr<rectangle>();
    auto previous = object::tracking_from(owner.get());
    view.content_item()->add(previous);
    REQUIRE(view.content_item()->children().size() == 1);
    owner = make_ptr<rectangle>();
    REQUIRE_FALSE(previous);
    view.content_item()->add(object::tracking_from(owner.get()));
    view.content_item()->polish_tree();
    REQUIRE(view.content_item()->children().size() == 1);
    CHECK(view.content_item()->children().front().get() == owner.get());
}
