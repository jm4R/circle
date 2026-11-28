#include <catch2/catch.hpp>
#include <circle/animation_driver.hpp>
#include <circle/color_animation.hpp>
#include <circle/number_animation.hpp>
#include <circle/parallel_animation.hpp>
#include <circle/property_action.hpp>
#include <circle/runtime.hpp>
#include <circle/sequential_animation.hpp>

using namespace circle;

TEST_CASE(
    "Standalone number animation samples elapsed time across loop boundaries",
    "[animation-group]")
{
    runtime host;
    property<unit> target{0};
    number_animation animation{target};
    animation.from = 0;
    animation.to = 100;
    animation.duration = 400;
    int finished = 0;
    animation.finished += [&] { ++finished; };

    SECTION("Finite loops finish even if one frame crosses several cycles")
    {
        animation.loops = 3;
        animation.start();
        host.advance(std::chrono::milliseconds{50});
        REQUIRE(*target == Approx(12.5));
        host.advance(std::chrono::milliseconds{950});
        REQUIRE(*target == Approx(50));
        REQUIRE(animation.running);
        REQUIRE(finished == 0);
        host.advance(std::chrono::milliseconds{450});
        REQUIRE(*target == Approx(100));
        REQUIRE_FALSE(animation.running);
        REQUIRE(finished == 1);
        host.advance(std::chrono::milliseconds{500});
        REQUIRE(finished == 1);
    }

    SECTION("An infinite animation wraps exactly on the loop boundary")
    {
        animation.loops = -1;
        animation.start();
        host.advance(std::chrono::milliseconds{400});
        REQUIRE(*target == Approx(0));
        host.advance(std::chrono::milliseconds{1000});
        REQUIRE(*target == Approx(50));
        REQUIRE(animation.running);
        REQUIRE(finished == 0);
    }
}

TEST_CASE("Zero-loop numeric animations skip assignments", "[animation-group]")
{
    runtime host;
    property<unit> target{12};
    SECTION("standalone")
    {
        number_animation animation{target};
        animation.to = 50;
        animation.loops = 0;
        int finished = 0;
        animation.finished += [&] { ++finished; };
        animation.start();
        REQUIRE(animation.running);
        REQUIRE(finished == 0);
        host.advance(std::chrono::milliseconds{100});
        REQUIRE(animation.running);
        REQUIRE(finished == 0);
        animation.stop();
    }
    SECTION("sequential child")
    {
        sequential_animation group;
        auto skipped = group.add<number_animation>(target);
        skipped->loops = 0;
        skipped->to = 50;
        auto next = group.add<number_animation>(target);
        next->to = 22;
        next->duration = 100;
        group.start();
        REQUIRE(next->running);
        REQUIRE(*target == 12);
        host.advance(std::chrono::milliseconds{100});
        REQUIRE(*target == 22);
        REQUIRE_FALSE(group.running);
        return;
    }
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(*target == 12);
    REQUIRE_FALSE(host.animation_driver().running());
}

namespace {
tracking_ptr<number_animation> add_number(animation_group& group,
                                          property<unit>& target, unit to,
                                          int duration)
{
    auto result = group.add<number_animation>(target);
    result->to = to;
    result->duration = duration;
    return result;
}
} // namespace

TEST_CASE("Sequential animations carry time across child and loop boundaries",
          "[animation-group]")
{
    runtime host;
    property<unit> x{0}, y{0};
    sequential_animation group;
    auto first = add_number(group, x, 100, 100);
    auto second = add_number(group, y, 200, 100);
    int finished{};
    group.finished += [&] { ++finished; };
    group.start();
    REQUIRE(first->running);
    REQUIRE_FALSE(second->running);
    host.advance(std::chrono::milliseconds{150});
    REQUIRE(*x == 100);
    REQUIRE(*y == 100);
    REQUIRE(group.running);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*y == 200);
    REQUIRE_FALSE(group.running);
    REQUIRE(finished == 1);
    REQUIRE_FALSE(host.animation_driver().running());

    first->from = 0;
    second->from = 0;
    first->loops = 2;
    group.loops = 2;
    group.start();
    host.advance(std::chrono::milliseconds{450});
    REQUIRE(*x == 50);
    REQUIRE(first->running);
    host.advance(std::chrono::milliseconds{150});
    REQUIRE_FALSE(group.running);
    REQUIRE(finished == 2);
}

TEST_CASE("Parallel animations share a clock and wait for the longest child",
          "[animation-group]")
{
    runtime host;
    property<unit> x{0}, y{0};
    parallel_animation group;
    add_number(group, x, 100, 100);
    add_number(group, y, 200, 200);
    group.running = true;
    host.advance(std::chrono::milliseconds{150});
    REQUIRE(*x == 100);
    REQUIRE(*y == 150);
    REQUIRE(group.running);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*y == 200);
    REQUIRE_FALSE(group.running);
    REQUIRE_FALSE(host.animation_driver().running());
}

TEST_CASE("Animation groups nest and stop all managed descendants",
          "[animation-group]")
{
    runtime host;
    property<unit> x{0}, y{0}, z{0};
    sequential_animation outer;
    auto inner = outer.add<parallel_animation>();
    add_number(*inner, x, 100, 100);
    add_number(*inner, y, 200, 200);
    add_number(outer, z, 50, 100);
    outer.start();
    host.advance(std::chrono::milliseconds{250});
    REQUIRE(*x == 100);
    REQUIRE(*y == 200);
    REQUIRE(*z == 25);
    outer.stop();
    REQUIRE_FALSE(outer.running);
    REQUIRE_FALSE(inner->running);
    REQUIRE_FALSE(host.animation_driver().running());
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(*z == 25);
}

TEST_CASE("Animation group cancellation and target destruction do not finish",
          "[animation-group]")
{
    runtime host;
    auto target = std::make_unique<property<unit>>(0);
    parallel_animation group;
    add_number(group, *target, 100, 100);
    int finished{};
    group.finished += [&] { ++finished; };
    group.start();
    target.reset();
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(group.running);
    REQUIRE(finished == 0);
    REQUIRE_FALSE(host.animation_driver().running());
    group.clear();
    group.start();
    REQUIRE_FALSE(group.running);
    REQUIRE(finished == 1);
}

TEST_CASE("Destroying an animation group during a sample cancels safely",
          "[animation-group]")
{
    runtime host;
    property<unit> target{0};
    auto group = make_ptr<sequential_animation>();
    auto child = add_number(*group, target, 100, 100);
    target.value_changed() += [&] { group = nullptr; };
    group->start();
    host.advance(std::chrono::milliseconds{25});
    REQUIRE_FALSE(group);
    REQUIRE_FALSE(child);
    REQUIRE_FALSE(host.animation_driver().running());
}

TEST_CASE("Animation groups restart from completion and reject running edits",
          "[animation-group]")
{
    runtime host;
    property<unit> target{0};
    sequential_animation group;
    add_number(group, target, 100, 100);
    int finished{};
    group.finished += [&] {
        if (++finished == 1)
        {
            group.start();
        }
    };
    group.start();
    REQUIRE_THROWS_AS(group.clear(), std::logic_error);
    REQUIRE_THROWS_AS(group.add<number_animation>(target), std::logic_error);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(group.running);
    REQUIRE(finished == 1);
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(group.running);
    REQUIRE(finished == 2);
}

TEST_CASE("Infinite animation groups advance without blocking the runtime",
          "[animation-group]")
{
    runtime host;
    property<unit> target{0};
    sequential_animation group;
    auto child = add_number(group, target, 100, 100);
    child->from = -1;
    group.loops = -1;
    group.start();
    host.advance(std::chrono::milliseconds{250});
    REQUIRE(*target == Approx(49.5));
    REQUIRE(group.running);
    group.stop();
    REQUIRE_FALSE(host.animation_driver().running());
}

TEST_CASE("Grouped children cannot register or start independently",
          "[animation-group]")
{
    runtime host;
    property<unit> target{0};
    sequential_animation group;
    auto child = add_number(group, target, 100, 100);
    REQUIRE_THROWS_AS(child->start(), std::logic_error);
    REQUIRE_FALSE(child->running);
    REQUIRE_FALSE(host.animation_driver().running());
    group.start();
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(*target == 100);
    REQUIRE_FALSE(group.running);
}

TEST_CASE("Animation group restart during a sample defers the new run",
          "[animation-group]")
{
    runtime host;
    property<unit> target{0};
    sequential_animation group;
    add_number(group, target, 100, 100);
    bool restart = true;
    target.value_changed() += [&] {
        if (std::exchange(restart, false))
        {
            group.stop();
            group.start();
        }
    };
    group.start();
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 50);
    REQUIRE(group.running);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 75);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 100);
    REQUIRE_FALSE(group.running);
}

TEST_CASE("Animation group sample exceptions cancel all parallel children",
          "[animation-group]")
{
    runtime host;
    property<unit> x{0}, y{0};
    parallel_animation group;
    auto first = add_number(group, x, 100, 100);
    auto second = add_number(group, y, 100, 100);
    x.value_changed() += [] { throw std::runtime_error("sample failed"); };
    group.start();
    REQUIRE_THROWS_AS(host.advance(std::chrono::milliseconds{50}),
                      std::runtime_error);
    REQUIRE_FALSE(group.running);
    REQUIRE_FALSE(first->running);
    REQUIRE_FALSE(second->running);
    REQUIRE_FALSE(host.animation_driver().running());
}

TEST_CASE("Parallel group restart from a child stop resets every sibling",
          "[animation-group]")
{
    runtime host;
    property<unit> x{0}, y{0};
    parallel_animation group;
    auto first = add_number(group, x, 100, 100);
    add_number(group, y, 100, 100);
    bool restart = true;
    first->running.value_changed() += [&] {
        if (!first->running && std::exchange(restart, false))
        {
            group.start();
        }
    };
    group.start();
    host.advance(std::chrono::milliseconds{50});
    group.stop();
    REQUIRE(group.running);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*x == 75);
    REQUIRE(*y == 75);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE_FALSE(group.running);
}

TEST_CASE("Group destruction during child completion cancels safely",
          "[animation-group]")
{
    runtime host;
    property<unit> x{0}, y{0};
    auto group = make_ptr<parallel_animation>();
    auto first = add_number(*group, x, 100, 100);
    auto second = add_number(*group, y, 200, 200);
    first->running.value_changed() += [&] {
        if (!first->running)
        {
            group = nullptr;
        }
    };
    group->start();
    host.advance(std::chrono::milliseconds{100});
    REQUIRE_FALSE(group);
    REQUIRE_FALSE(first);
    REQUIRE_FALSE(second);
    REQUIRE_FALSE(host.animation_driver().running());
}

TEST_CASE("Explicit group runtime clocks children created without a runtime",
          "[animation-group]")
{
    property<unit> target{0};
    auto child = make_ptr<number_animation>(target);
    child->duration = 100;
    child->to = 100;
    runtime host;
    sequential_animation group{host};
    group.append(ptr<animation>{std::move(child)});
    group.start();
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 50);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 100);
    REQUIRE_FALSE(group.running);
}

TEST_CASE(
    "Numeric animation distinguishes explicit zero and unset start values",
    "[animation-group]")
{
    runtime host;
    property<unit> target{100};
    number_animation animation{target};
    animation.from = 0;
    animation.to = 200;
    animation.duration = 100;
    animation.start();
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 100);
    animation.stop();
    target = 80;
    animation.from = std::numeric_limits<unit>::quiet_NaN();
    animation.start();
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 140);
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*target == 200);
    REQUIRE_FALSE(animation.running);
}

TEST_CASE("ColorAnimation interpolates channels from the current value",
          "[animation-group]")
{
    runtime host;
    property<color> fill{color{0, 0, 0, 255}};
    color_animation fade{fill};
    fade.to = color{200, 100, 0, 55};
    fade.duration = 100;
    int finished = 0;
    fade.finished += [&] { ++finished; };
    fade.start();
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*fill == color{100, 50, 0, 155});
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*fill == color{200, 100, 0, 55});
    REQUIRE(finished == 1);

    fade.from = color{0, 0, 0, 0};
    fade.to = color{0, 0, 200, 255};
    fade.start();
    host.advance(std::chrono::milliseconds{25});
    REQUIRE(*fill == color{0, 0, 50, 64});
    fade.stop();
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(*fill == color{0, 0, 50, 64});
}

TEST_CASE("PauseAnimation delays the next sequential step", "[animation-group]")
{
    runtime host;
    property<unit> x{0};
    property<color> fill{color{255, 255, 255}};
    sequential_animation steps;
    auto move = steps.add<number_animation>(x);
    move->to = 10;
    move->duration = 50;
    auto wait = steps.add<pause_animation>();
    wait->duration = 100;
    auto tint = steps.add<color_animation>(fill);
    tint->to = color{0, 0, 0};
    tint->duration = 50;
    steps.start();
    host.advance(std::chrono::milliseconds{50});
    REQUIRE(*x == 10);
    host.advance(std::chrono::milliseconds{99});
    REQUIRE(*fill == color{255, 255, 255});
    host.advance(std::chrono::milliseconds{26});
    REQUIRE(fill->r == 128);
    host.advance(std::chrono::milliseconds{25});
    REQUIRE(*fill == color{0, 0, 0});
    REQUIRE_FALSE(steps.running);
}

TEST_CASE("Zero-length NumberAnimation completes inside start like Qt")
{
    runtime host;
    property<unit> value{0};
    number_animation animation(value);
    animation.to = 50;
    animation.duration = 0;
    int finished = 0;
    animation.finished += [&] { ++finished; };
    animation.start();
    REQUIRE(*value == 50);
    REQUIRE_FALSE(*animation.running);
    REQUIRE(finished == 1);
}

TEST_CASE("NumberAnimation rejects a negative duration")
{
    runtime host;
    property<unit> value{0};
    number_animation animation(value);
    animation.duration = 120;
    animation.duration = -5;
    REQUIRE(*animation.duration == 120);
}

TEST_CASE("Zero-loop top-level animations preserve running without scheduling",
          "[animation-group][zero-loops]")
{
    enum class kind
    {
        number,
        tint,
        pause,
        action,
        sequence,
        parallel,
        empty_sequence,
        empty_parallel
    };
    runtime host;
    property<unit> value{12};
    property<color> fill{color{0x22d3ee}};
    property<bool> flag{false};
    const auto type = GENERATE(kind::number, kind::tint, kind::pause,
                               kind::action, kind::sequence, kind::parallel,
                               kind::empty_sequence, kind::empty_parallel);
    ptr<animation> selected;
    if (type == kind::number)
    {
        auto a = make_ptr<number_animation>(value);
        a->to = 50;
        a->duration = 40;
        selected = ptr<animation>{std::move(a)};
    }
    else if (type == kind::tint)
    {
        auto a = make_ptr<color_animation>(fill);
        a->to = 0xf59e0b;
        a->duration = 40;
        selected = ptr<animation>{std::move(a)};
    }
    else if (type == kind::pause)
    {
        auto a = make_ptr<pause_animation>();
        a->duration = 40;
        selected = ptr<animation>{std::move(a)};
    }
    else if (type == kind::action)
    {
        auto a = make_ptr<property_action<bool>>(flag);
        a->value = true;
        selected = ptr<animation>{std::move(a)};
    }
    else
    {
        ptr<animation_group> a;
        if (type == kind::sequence || type == kind::empty_sequence)
        {
            a = ptr<animation_group>{make_ptr<sequential_animation>()};
        }
        else
        {
            a = ptr<animation_group>{make_ptr<parallel_animation>()};
        }
        if (type == kind::sequence || type == kind::parallel)
        {
            a->add<property_action<bool>>(flag)->value = true;
        }
        selected = ptr<animation>{std::move(a)};
    }
    int finished = 0;
    selected->finished += [&] { ++finished; };
    selected->loops = 0;
    selected->start();
    REQUIRE(selected->running);
    REQUIRE(finished == 0);
    REQUIRE(*value == 12);
    REQUIRE(*fill == color{0x22d3ee});
    REQUIRE_FALSE(flag);
    REQUIRE_FALSE(host.animation_driver().running());
    host.advance(std::chrono::milliseconds{100});
    REQUIRE(selected->running);
    REQUIRE(finished == 0);
    selected->stop();
    REQUIRE_FALSE(selected->running);
    REQUIRE(finished == 0);
    selected->loops = 1;
    selected->start();
    host.advance(std::chrono::milliseconds{1000});
    REQUIRE_FALSE(selected->running);
    REQUIRE(finished == 1);
    REQUIRE_FALSE(host.animation_driver().running());
}
