#include <circle/number_animation.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <catch2/catch.hpp>

#include "private/elapsed_clock.hpp"

#include <chrono>
#include <memory>
#include <thread>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

TEST_CASE("Application clock preserves sub-millisecond remainder",
          "[runtime][clock]")
{
    using clock = std::chrono::steady_clock;
    clock::time_point previous{};

    REQUIRE(detail::elapsed_milliseconds(previous,
                                         clock::time_point{600us}) == 0ms);
    REQUIRE(detail::elapsed_milliseconds(previous,
                                         clock::time_point{1200us}) == 1ms);
    REQUIRE(detail::elapsed_milliseconds(previous,
                                         clock::time_point{1800us}) == 0ms);
    REQUIRE(detail::elapsed_milliseconds(previous,
                                         clock::time_point{2400us}) == 1ms);
    REQUIRE(previous == clock::time_point{2ms});
}

TEST_CASE("Host runtime advances timers without SDL", "[runtime][timer]")
{
    runtime host;
    int wakes = 0;
    int triggers = 0;
    host.wake_requested.connect([&] { ++wakes; });

    timer timeout{host};
    timeout.interval = 10;
    timeout.triggered.connect([&] { ++triggers; });
    timeout.start();

    REQUIRE(wakes == 1);
    REQUIRE(host.state().next_timer == 10ms);
    REQUIRE(host.advance(9ms).next_timer == 1ms);
    REQUIRE(triggers == 0);
    REQUIRE_FALSE(host.advance(1ms).next_timer);
    REQUIRE(triggers == 1);
    REQUIRE_FALSE(timeout.running);
}

TEST_CASE("Host runtime coalesces repeating timer backlog and permits destruction",
          "[runtime][timer]")
{
    runtime host;
    int triggers = 0;
    auto timeout = std::make_unique<timer>(host);
    timeout->interval = 5;
    timeout->repeat = true;
    timeout->triggered.connect([&] {
        ++triggers;
        timeout.reset();
    });
    timeout->start();

    const auto state = host.advance(50ms);
    REQUIRE(triggers == 1);
    REQUIRE_FALSE(state.next_timer);
}

TEST_CASE("Manual runtime clock exposes balanced continuous demand",
          "[runtime][animation]")
{
    runtime host;
    std::vector<bool> transitions;
    host.continuous_render_changed.connect(
        [&](bool active) { transitions.push_back(active); });

    property<unit> value{0};
    number_animation animation{value};
    animation.from = 0;
    animation.to = 10;
    animation.duration = 100;
    animation.start();

    REQUIRE(host.continuous_frames_requested());
    REQUIRE(transitions == std::vector<bool>{true});

    host.advance(50ms);
    REQUIRE(*value == Approx(5.0f));
    REQUIRE(animation.running);

    host.advance(50ms);
    REQUIRE(*value == Approx(10.0f));
    REQUIRE_FALSE(animation.running);
    REQUIRE_FALSE(host.continuous_frames_requested());
    REQUIRE(transitions == (std::vector<bool>{true, false}));

    auto first = host.request_continuous_frames();
    auto second = host.request_continuous_frames();
    REQUIRE(host.continuous_frames_requested());
    first.reset();
    REQUIRE(host.continuous_frames_requested());
    second.reset();
    REQUIRE_FALSE(host.continuous_frames_requested());
}

TEST_CASE("Runtime wakes for an initial scene and enforces thread affinity",
          "[runtime][scene]")
{
    runtime host;
    int wakes = 0;
    host.wake_requested.connect([&] { ++wakes; });
    scene view{host, 20, 10};

    REQUIRE(wakes == 1);
    REQUIRE(&view.runtime_service() == &host);

    bool rejected = false;
    std::thread foreign([&] {
        try
        {
            view.request_update();
        }
        catch (const std::logic_error&)
        {
            rejected = true;
        }
    });
    foreign.join();
    REQUIRE(rejected);
}

TEST_CASE("Only one runtime can be current on a thread", "[runtime]")
{
    {
        runtime first;
        REQUIRE(runtime::current() == &first);
        REQUIRE_THROWS_AS(runtime{}, std::logic_error);
    }

    runtime replacement;
    REQUIRE(runtime::current() == &replacement);
}
