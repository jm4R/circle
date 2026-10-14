#include <catch2/catch.hpp>
#include <circle/animation_driver.hpp>
#include <circle/number_animation.hpp>
#include <circle/parallel_animation.hpp>
#include <circle/property_action.hpp>
#include <circle/runtime.hpp>
#include <circle/sequential_animation.hpp>

using namespace circle;

TEST_CASE("PropertyAction assigns arbitrary values immediately",
          "[property-action]")
{
    property<std::string> text{"before"};
    property_action<std::string> action{text};
    action.value = "after";
    int finished{};
    action.finished += [&] { ++finished; };
    action.start();
    REQUIRE(*text == "after");
    REQUIRE_FALSE(action.running);
    REQUIRE(finished == 1);
    action.value = "again";
    action.start();
    REQUIRE(*text == "again");
    REQUIRE(finished == 2);
}

TEST_CASE("PropertyAction participates at sequential boundaries without a tick",
          "[property-action]")
{
    runtime host;
    property<bool> active{false};
    property<unit> x{0};
    sequential_animation group;
    auto before = group.add<property_action<bool>>(active);
    before->value = true;
    auto middle = group.add<number_animation>(x);
    middle->to = 100;
    middle->duration = 100;
    auto after = group.add<property_action<bool>>(active);
    after->value = false;
    group.start();
    REQUIRE(*active);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(*x == 100);
    REQUIRE_FALSE(*active);
    REQUIRE_FALSE(group.running);
}

TEST_CASE("Zero-time property action groups finish or loop without spinning",
          "[property-action]")
{
    runtime host;
    property<int> target{0};
    parallel_animation group;
    auto action = group.add<property_action<int>>(target);
    action->value = 42;
    group.start();
    REQUIRE(*target == 42);
    REQUIRE_FALSE(group.running);
    REQUIRE_FALSE(host.animation_driver().running());
    group.loops = -1;
    int actions{};
    action->finished += [&] { ++actions; };
    group.start();
    REQUIRE(group.running);
    REQUIRE(actions == 1);
    host.advance(std::chrono::milliseconds{1000});
    REQUIRE(group.running);
    REQUIRE(actions == 2);
    group.stop();
    REQUIRE_FALSE(host.animation_driver().running());
}

TEST_CASE(
    "PropertyAction follows moved targets and tolerates target destruction",
    "[property-action]")
{
    auto target = std::make_unique<property<int>>(0);
    property_action<int> action{*target};
    property<int> moved{std::move(*target)};
    action.value = 3;
    target.reset();
    action.start();
    REQUIRE(*moved == 3);
    auto doomed = std::make_unique<property<int>>(0);
    action.set_target(*doomed);
    doomed.reset();
    int finished{};
    action.finished += [&] { ++finished; };
    action.start();
    REQUIRE_FALSE(action.running);
    REQUIRE(finished == 0);
}

TEST_CASE("PropertyAction can destroy itself or its group during assignment",
          "[property-action]")
{
    property<int> target{0};
    auto action = make_ptr<property_action<int>>(target);
    action->value = 3;
    auto connection = target.value_changed().connect([&] { action = nullptr; });
    action->start();
    REQUIRE_FALSE(action);
    connection.disconnect();

    auto group = make_ptr<sequential_animation>();
    auto child = group->add<property_action<int>>(target);
    child->value = 4;
    target.value_changed() += [&] { group = nullptr; };
    group->start();
    REQUIRE_FALSE(group);
    REQUIRE_FALSE(child);
}
