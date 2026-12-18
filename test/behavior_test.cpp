#include <catch2/catch.hpp>
#include <circle/animation_driver.hpp>
#include <circle/application.hpp>
#include <circle/behavior.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/reactive/transaction.hpp>
#include <circle/rectangle.hpp>
#include <memory>
#include <type_traits>
#include <vector>

using namespace circle;

namespace {
class manual_driver : public animation_driver
{
public:
    using animation_driver::advance;
    int starts{}, stops{};

protected:
    void started() override { ++starts; }
    void stopped() override { ++stops; }
};
struct fixture
{
    application app;
    manual_driver* clock;
    fixture()
    {
        auto driver = std::make_unique<manual_driver>();
        clock = driver.get();
        app.install_animation_driver(std::move(driver));
    }
    ptr<number_animation> animator(int duration = 100)
    {
        auto result = make_ptr<number_animation>();
        result->duration = duration;
        return result;
    }
};
} // namespace

TEST_CASE("Restarting another animation during a tick defers its sample",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    owner->height = 0.f;
    owner->behavior_on(owner->width, f.animator());
    owner->behavior_on(owner->height, f.animator());
    auto connection =
        owner->width.value_changed().connect([&] { owner->height = 200.f; });
    owner->width = 100.f;
    owner->height = 100.f;
    f.clock->advance(50);
    REQUIRE(owner->width == 50.f);
    REQUIRE(owner->height == 0.f);
    connection.disconnect();
    f.clock->advance(50);
    REQUIRE(owner->height == 100.f);
    REQUIRE(f.clock->starts == 1);
    REQUIRE(f.clock->stops == 0);
}

TEST_CASE("Stopped registration can be reused before the tick ends",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    owner->height = 0.f;
    owner->behavior_on(owner->width, f.animator());
    auto& second = owner->behavior_on(owner->height, f.animator());
    auto connection = owner->width.value_changed().connect([&] {
        second.enabled = false;
        second.enabled = true;
        owner->height = 200.f;
    });
    owner->width = 100.f;
    owner->height = 100.f;
    f.clock->advance(50);
    REQUIRE(owner->height == 100.f);
    connection.disconnect();
    f.clock->advance(50);
    REQUIRE(owner->height == 150.f);
    f.clock->advance(50);
    REQUIRE(owner->height == 200.f);
    REQUIRE_FALSE(f.clock->running());
    REQUIRE(f.clock->starts == 1);
    REQUIRE(f.clock->stops == 1);
}

TEST_CASE("Behavior restart keeps running and the driver registration",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    auto& b = owner->behavior_on(owner->width, f.animator());
    int running_changes = 0;
    b.running().value_changed() += [&] { ++running_changes; };
    owner->width = 100.f;
    f.clock->advance(25);
    owner->width = 200.f;
    REQUIRE(running_changes == 1);
    REQUIRE(f.clock->starts == 1);
    REQUIRE(f.clock->stops == 0);
    f.clock->advance(100);
    REQUIRE(owner->width == 200.f);
    REQUIRE(running_changes == 2);
    REQUIRE(f.clock->stops == 1);
}

TEST_CASE("Behavior publishes samples, not the requested target", "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 100.f;
    auto& b = owner->behavior_on(owner->width, f.animator());
    static_assert(
        std::is_same_v<decltype(b.running()), const property_view<bool>&>);
    static_assert(
        std::is_same_v<decltype(b.target_value()), const property_view<unit>&>);
    property<bool> running = BIND_EQ(b.running());
    property<unit> target = BIND_EQ(b.target_value());
    property<unit> twice = BIND((owner->width, w), 2 * w);
    std::vector<unit> seen;
    twice.value_changed() += [&] { seen.push_back(*twice); };
    owner->width = 300.f;
    REQUIRE(owner->width == 100.f);
    REQUIRE(b.target_value() == 300.f);
    REQUIRE(target == 300.f);
    REQUIRE(*running);
    REQUIRE(seen.empty());
    f.clock->advance(50);
    REQUIRE(owner->width == 200.f);
    REQUIRE(twice == 400.f);
    f.clock->advance(50);
    REQUIRE(owner->width == 300.f);
    REQUIRE(seen == std::vector<unit>{400, 600});
    REQUIRE_FALSE(*running);
    REQUIRE_FALSE(*b.running());
    REQUIRE_FALSE(f.clock->running());
    REQUIRE(f.clock->starts == f.clock->stops);
}

TEST_CASE("Behavior retains bindings and survives replacement", "[behavior]")
{
    fixture f;
    property<unit> source{100}, other{500};
    trackable<rectangle> owner;
    owner->width = BIND_EQ(source);
    auto& b = owner->behavior_on(owner->width, f.animator());
    source = 300.f;
    f.clock->advance(50);
    REQUIRE(owner->width == 200.f);
    source = 400.f;
    f.clock->advance(100);
    REQUIRE(owner->width == 400.f);
    owner->width = BIND_EQ(other);
    f.clock->advance(100);
    REQUIRE(owner->width == 500.f);
    other = 600.f;
    f.clock->advance(100);
    REQUIRE(owner->width == 600.f);
    owner->width = 700.f;
    other = 900.f;
    f.clock->advance(100);
    REQUIRE(owner->width == 700.f);
    REQUIRE(b.attached());
}

TEST_CASE("Behavior retargets from the current sample without duplicate ticks",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    auto& b = owner->behavior_on(owner->width, f.animator());
    owner->width = 100.f;
    f.clock->advance(50);
    owner->width = 100.f;
    f.clock->advance(25);
    REQUIRE(owner->width == 75.f);
    owner->width = 0.f;
    f.clock->advance(50);
    REQUIRE(owner->width == 37.5f);
    owner->width = 37.5f;
    REQUIRE_FALSE(*b.running());
    f.clock->advance(100);
    REQUIRE(owner->width == 37.5f);
    owner->width = 0.f;
    f.clock->advance(100);
    owner->width = 100.f;
    f.clock->advance(50);
    REQUIRE(owner->width == 50.f);
}

TEST_CASE("Behavior bypass and detach preserve synchronous notification phases",
          "[behavior]")
{
    fixture f;
    property<unit> source{0};
    trackable<rectangle> owner;
    owner->width = BIND_EQ(source);
    auto& b = owner->behavior_on(owner->width, f.animator());
    source = 100.f;
    f.clock->advance(25);
    b.enabled = false;
    REQUIRE(owner->width == 100.f);
    int notifications = 0;
    owner->width.value_changed() += [&] { ++notifications; };
    source = 200.f;
    REQUIRE(owner->width == 200.f);
    REQUIRE(notifications == 1);
    b.enabled = true;
    b.animation().duration = 0;
    source = 300.f;
    REQUIRE(owner->width == 300.f);
    b.animation().duration = -10;
    source = 400.f;
    REQUIRE(owner->width == 400.f);
    b.animation().duration = 100;
    source = 500.f;
    b.detach();
    REQUIRE(owner->width == 500.f);
    REQUIRE_FALSE(b.attached());
    source = 600.f;
    REQUIRE(owner->width == 600.f);
}

TEST_CASE("Behavior keeps animator identity and loop configuration",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    auto animator = f.animator();
    auto* identity = animator.get();
    animator->loops = 2;
    int finished = 0;
    animator->finished += [&] { ++finished; };
    auto& b = owner->behavior_on(owner->width, std::move(animator));
    REQUIRE(&b.animation() == identity);
    owner->width = 100.f;
    f.clock->advance(100);
    REQUIRE(*b.running());
    f.clock->advance(50);
    REQUIRE(owner->width == 50.f);
    f.clock->advance(50);
    REQUIRE(finished == 1);
    b.animation().loops = -1;
    owner->width = 200.f;
    f.clock->advance(100);
    REQUIRE(*b.running());
    b.enabled = false;
    REQUIRE_FALSE(f.clock->running());
}

TEST_CASE("Behavior accepts a new request from a sample callback", "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    auto& b = owner->behavior_on(owner->width, f.animator());
    int finished = 0;
    b.animation().finished += [&] { ++finished; };
    bool redirected = false;
    owner->width.value_changed() += [&] {
        if (!redirected)
        {
            redirected = true;
            owner->width = 200.f;
        }
    };
    owner->width = 100.f;
    f.clock->advance(100); // final sample of old run redirects it
    REQUIRE(*b.running());
    REQUIRE(finished == 0);
    f.clock->advance(50);
    REQUIRE(owner->width == 150.f);
    f.clock->advance(50);
    REQUIRE(finished == 1);
}

TEST_CASE("Driver defers animations started by another animation callback",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    owner->height = 0.f;
    owner->behavior_on(owner->width, f.animator());
    owner->behavior_on(owner->height, f.animator());
    owner->width.value_changed() += [&] { owner->height = 100.f; };
    owner->width = 100.f;
    f.clock->advance(50);
    REQUIRE(owner->width == 50.f);
    REQUIRE(owner->height == 0.f);
    f.clock->advance(50);
    REQUIRE(owner->height == 50.f);
    f.clock->advance(50);
    REQUIRE(owner->height == 100.f);
}

TEST_CASE("Behavior cancels when property dies before its owner", "[behavior]")
{
    fixture f;
    object owner;
    auto target = std::make_unique<property<unit>>(0.f);
    auto& b = owner.behavior_on(*target, f.animator());
    *target = 100.f;
    target.reset();
    REQUIRE_FALSE(b.attached());
    REQUIRE_FALSE(f.clock->running());
    f.clock->advance(100);
}

TEST_CASE("Behavior permits owner destruction during either notification phase",
          "[behavior]")
{
    fixture f;
    auto owner = std::make_unique<rectangle>();
    owner->width = 0.f;
    owner->behavior_on(owner->width, f.animator());
    SECTION("changing")
    {
        owner->width.value_changing() += [&] { owner.reset(); };
    }
    SECTION("changed")
    {
        owner->width.value_changed() += [&] { owner.reset(); };
    }
    owner->width = 100.f;
    f.clock->advance(50);
    REQUIRE_FALSE(owner);
    REQUIRE_FALSE(f.clock->running());
}

TEST_CASE("Behavior rejects a duplicate attachment", "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    owner->behavior_on(owner->width, f.animator());
    REQUIRE_THROWS_AS(owner->behavior_on(owner->width, f.animator()),
                      std::logic_error);
    owner->width = 100.f;
    f.clock->advance(100);
    REQUIRE(owner->width == 100.f);
    auto bound = make_ptr<number_animation>(owner->height);
    REQUIRE_THROWS_AS(owner->behavior_on(owner->height, std::move(bound)),
                      std::logic_error);
}

TEST_CASE(
    "Behavior follows property moves and invalidates displaced registration",
    "[behavior]")
{
    fixture f;
    object owner;
    property<unit> first{0}, second{10};
    auto& a = owner.behavior_on(first, f.animator());
    auto& b = owner.behavior_on(second, f.animator());
    first = 100.f;
    second = 200.f;
    second = std::move(first);
    REQUIRE_FALSE(b.attached());
    f.clock->advance(50);
    REQUIRE(second == 50.f);
    REQUIRE(a.attached());
    property<unit> third{std::move(second)};
    f.clock->advance(50);
    REQUIRE(third == 100.f);
}

TEST_CASE("Behavior accepts final transaction goal and source invalidation",
          "[behavior]")
{
    fixture f;
    object owner;
    auto source = std::make_unique<property<unit>>(0.f);
    property<unit> target = BIND_EQ(*source);
    owner.behavior_on(target, f.animator());
    {
        transaction change{*source};
        *source = 50.f;
        *source = 100.f;
        change.commit();
    }
    REQUIRE(target == 0.f);
    source.reset();
    f.clock->advance(100);
    REQUIRE(target == 100.f);
}

TEST_CASE("Standalone number_animation supports default construction and "
          "finished chains",
          "[behavior]")
{
    fixture f;
    property<unit> target{0};
    number_animation first;
    first.set_target(target);
    first.duration = 100;
    first.to = 100.f;
    number_animation second{target};
    second.duration = 100;
    second.to = 200.f;
    first.finished += [&] { second.start(); };
    first.start();
    f.clock->advance(100);
    REQUIRE(target == 100.f);
    f.clock->advance(100);
    REQUIRE(target == 200.f);
    REQUIRE_FALSE(f.clock->running());
}

TEST_CASE("Standalone animation cancels on target destruction", "[behavior]")
{
    fixture f;
    auto target = std::make_unique<property<unit>>(0.f);
    number_animation animation{*target};
    animation.to = 100.f;
    animation.start();
    target.reset();
    REQUIRE_FALSE(*animation.running);
    REQUIRE_FALSE(f.clock->running());
}

TEST_CASE("Behavior handles destruction from target and running observers",
          "[behavior]")
{
    fixture f;
    auto owner = std::make_unique<rectangle>();
    owner->width = 0.f;
    auto& b = owner->behavior_on(owner->width, f.animator());
    SECTION("target value")
    {
        b.target_value().value_changed() += [&] { owner.reset(); };
        owner->width = 100.f;
    }
    SECTION("running")
    {
        b.running().value_changed() += [&] { owner.reset(); };
        owner->width = 100.f;
    }
    REQUIRE_FALSE(owner);
    REQUIRE_FALSE(f.clock->running());
}

TEST_CASE("Driver skips a registration cancelled by an earlier callback",
          "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 0.f;
    owner->height = 0.f;
    owner->behavior_on(owner->width, f.animator());
    auto& other = owner->behavior_on(owner->height, f.animator());
    owner->width.value_changed() += [&] { other.enabled = false; };
    owner->width = 100.f;
    owner->height = 200.f;
    f.clock->advance(50);
    REQUIRE(owner->height == 200.f);
    REQUIRE_FALSE(*other.running());
}

TEST_CASE("Behavior can be disabled while configuring a restart", "[behavior]")
{
    fixture f;
    trackable<rectangle> owner;
    owner->width = 10.f;
    auto& b = owner->behavior_on(owner->width, f.animator());
    SECTION("from")
    {
        b.animation().from.value_changed() += [&] { b.enabled = false; };
    }
    SECTION("to")
    {
        b.animation().to.value_changed() += [&] { b.enabled = false; };
    }
    owner->width = 100.f;
    REQUIRE_FALSE(*b.running());
    REQUIRE(owner->width == 100.f);
    REQUIRE_FALSE(f.clock->running());
}

TEST_CASE("Standalone animator can be destroyed in its sample callback",
          "[behavior]")
{
    fixture f;
    property<unit> target{0.f};
    auto animation = std::make_unique<number_animation>(target);
    animation->to = 100.f;
    animation->duration = 100;
    target.value_changed() += [&] { animation.reset(); };
    animation->start();
    f.clock->advance(50);
    REQUIRE_FALSE(animation);
    REQUIRE_FALSE(f.clock->running());
}
