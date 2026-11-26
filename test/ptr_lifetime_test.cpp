#include <catch2/catch.hpp>
#include <circle/item.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
using namespace circle;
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
    view.content_item->add(previous);
    REQUIRE(view.content_item->children().size() == 1);
    owner = make_ptr<rectangle>();
    REQUIRE_FALSE(previous);
    view.content_item->add(object::tracking_from(owner.get()));
    view.content_item->polish_tree();
    REQUIRE(view.content_item->children().size() == 1);
    CHECK(view.content_item->children().front().get() == owner.get());
}
