#include <circle/number_animation.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <catch2/catch.hpp>

#include <chrono>
#include <memory>
#include <thread>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

TEST_CASE("Runtime clock preserves sub-millisecond remainder",
          "[runtime][clock]")
{
    runtime host;
    timer tick{host};
    tick.interval = 1;
    tick.repeat = true;
    int triggers = 0;
    tick.triggered.connect([&] { ++triggers; });
    tick.start();

    host.advance(600us);
    REQUIRE(triggers == 0);
    host.advance(600us);
    REQUIRE(triggers == 1);
    host.advance(-5ms);
    host.advance(400us);
    REQUIRE(triggers == 1);
    host.advance(400us);
    REQUIRE(triggers == 2);
}

TEST_CASE("Host runtime advances timers without SDL", "[runtime][timer]")
{
    runtime host;
    runtime other;
    int wakes = 0;
    runtime* callback_runtime = nullptr;
    int triggers = 0;
    host.wake_requested.connect([&] { ++wakes; });

    timer timeout{host};
    timeout.interval = 10;
    timeout.triggered.connect([&] {
        ++triggers;
        callback_runtime = runtime::current();
    });
    timeout.start();

    REQUIRE(wakes == 1);
    runtime_activation activate_other{other};
    REQUIRE(runtime::current() == &other);
    REQUIRE(host.state().next_timer == 10ms);
    REQUIRE(host.advance(9ms).next_timer == 1ms);
    REQUIRE(triggers == 0);
    REQUIRE_FALSE(host.advance(1ms).next_timer);
    REQUIRE(triggers == 1);
    REQUIRE_FALSE(timeout.running);
    REQUIRE(callback_runtime == &host);
    REQUIRE(runtime::current() == &other);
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

TEST_CASE("Animations retain their explicitly selected runtime",
          "[runtime][animation]")
{
    runtime first;
    runtime second;
    property<unit> first_value{0};
    property<unit> second_value{0};
    number_animation first_animation{first, first_value};
    number_animation second_animation{second, second_value};
    first_animation.to = 10;
    second_animation.to = 20;
    first_animation.duration = 100;
    second_animation.duration = 100;

    {
        runtime_activation activate_second{second};
        first_animation.start();
        second_animation.start();
    }

    first.advance(50ms);
    REQUIRE(*first_value == Approx(5.0f));
    REQUIRE(*second_value == Approx(0.0f));
    second.advance(25ms);
    REQUIRE(*first_value == Approx(5.0f));
    REQUIRE(*second_value == Approx(5.0f));
}

TEST_CASE("Default animations retain the runtime active at construction",
          "[runtime][animation]")
{
    runtime first;
    runtime second;
    property<unit> value{0};
    number_animation animation{value};
    animation.to = 10;
    animation.duration = 100;

    {
        runtime_activation activate_second{second};
        animation.start();
    }

    second.advance(50ms);
    REQUIRE(*value == Approx(0.0f));
    first.advance(50ms);
    REQUIRE(*value == Approx(5.0f));
}

#ifndef __EMSCRIPTEN__
TEST_CASE("Runtimes share immutable system typefaces", "[runtime][fonts]")
{
    runtime first;
    runtime second;
    font descriptor;

    const auto first_font = first.fonts().get(descriptor);
    const auto second_font = second.fonts().get(descriptor);

    REQUIRE(first_font.typeface);
    REQUIRE(first_font.typeface == second_font.typeface);
}
#endif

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

TEST_CASE("Runtime activation is nested and restores after exceptions",
          "[runtime]")
{
    runtime first;
    runtime second;
    REQUIRE(runtime::current() == &first);

    {
        runtime_activation activate_second{second};
        REQUIRE(runtime::current() == &second);
        {
            runtime_activation activate_first{first};
            REQUIRE(runtime::current() == &first);
        }
        REQUIRE(runtime::current() == &second);
    }
    REQUIRE(runtime::current() == &first);

    try
    {
        runtime_activation activate_second{second};
        throw std::runtime_error{"test"};
    }
    catch (const std::runtime_error&)
    {
    }
    REQUIRE(runtime::current() == &first);
}

TEST_CASE("Runtimes may be destroyed in arbitrary order", "[runtime]")
{
    auto first = std::make_unique<runtime>();
    auto second = std::make_unique<runtime>();
    REQUIRE(runtime::current() == first.get());

    first.reset();
    REQUIRE(runtime::current() == second.get());

    second.reset();
    REQUIRE(runtime::current() == nullptr);
}

TEST_CASE("A replacement runtime becomes current after the first is destroyed",
          "[runtime]")
{
    {
        runtime first;
        REQUIRE(runtime::current() == &first);
    }

    runtime replacement;
    REQUIRE(runtime::current() == &replacement);
}
