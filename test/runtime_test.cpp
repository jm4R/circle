#include "private/gfx.hpp"
#include "private/standard_fonts/standard_fonts.hpp"

#include <SDL3/SDL_events.h>
#include <circle/application.hpp>
#include <circle/diagnostics.hpp>
#include <circle/number_animation.hpp>
#include <circle/reactive/bind.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/timer.hpp>

#include <catch2/catch.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

namespace circle {
struct font_database_test_access
{
    static std::size_t custom_count(const font_database& value)
    {
        return value.custom_font_count_for_test();
    }

    static const std::string& emergency_family(const font_database& value)
    {
        return value.emergency_family_for_test();
    }
};
} // namespace circle

namespace circle {
struct runtime_test_access
{
    static runtime* set_current(runtime* value)
    {
        return runtime::set_current_for_test(value);
    }
};
} // namespace circle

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

TEST_CASE(
    "Host runtime coalesces repeating timer backlog and permits destruction",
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

TEST_CASE("Attached text retains its scene runtime during foreign activation",
          "[runtime][fonts]")
{
    runtime first;
    runtime second;
    scene first_scene{first, 100, 40};
    auto label = first_scene.content_item()->add<text>();

    {
        runtime_activation activate_second{second};
        label->text = "owned by the first scene";
        label->font.pixel_size = 20;
    }

    REQUIRE(label->scene() == &first_scene);
    REQUIRE(*label->implicit_width > 0);
    const auto width_with_foreign_activation = *label->implicit_width;
    auto* previous = runtime_test_access::set_current(nullptr);
    label->text = "still owned by the first scene";
    const auto had_no_active_runtime = runtime::current() == nullptr;
    const auto width_without_activation = *label->implicit_width;
    runtime_test_access::set_current(previous);
    REQUIRE(had_no_active_runtime);
    REQUIRE(width_without_activation != width_with_foreign_activation);
    REQUIRE(*label->implicit_height > 0);
}

TEST_CASE("Circle-owned application remains the compatibility runtime",
          "[runtime][application]")
{
    application app;
    REQUIRE(runtime::current() == &app);
    property<unit> value{0};
    auto animation = make_ptr<number_animation>(value);
    animation->to = 10;
    animation->duration = 100;
    animation->start();
    app.advance(50ms);
    REQUIRE(*value == Approx(5));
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
TEST_CASE("Runtime font overlays do not leak", "[runtime][fonts]")
{
    runtime first;
    runtime second;
    first.fonts().add_memory(
        reinterpret_cast<const std::byte*>(Roboto_Regular_ttf),
        Roboto_Regular_ttf_len);
    first.fonts().set_emergency_familly("Roboto");

    REQUIRE(font_database_test_access::custom_count(first.fonts()) == 1);
    REQUIRE(font_database_test_access::custom_count(second.fonts()) == 0);
    REQUIRE(font_database_test_access::emergency_family(first.fonts()) ==
            "roboto");
    REQUIRE(
        font_database_test_access::emergency_family(second.fonts()).empty());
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

TEST_CASE("Timer running property controls scheduling like QML Timer",
          "[runtime][timer]")
{
    runtime host;
    timer ticker{host};
    ticker.interval = 10;
    ticker.repeat = true;
    int triggers = 0;
    ticker.triggered.connect([&] { ++triggers; });

    ticker.running = true;
    REQUIRE(host.state().next_timer == 10ms);
    host.advance(6ms);
    ticker.start();
    REQUIRE(host.state().next_timer == 4ms);

    ticker.restart();
    REQUIRE(host.state().next_timer == 10ms);

    ticker.interval = 20;
    REQUIRE(host.state().next_timer == 20ms);
    host.advance(20ms);
    REQUIRE(triggers == 1);

    ticker.running = false;
    REQUIRE_FALSE(host.state().next_timer);
    host.advance(40ms);
    REQUIRE(triggers == 1);

    ticker.triggered_on_start = true;
    ticker.restart();
    REQUIRE(triggers == 1);
    host.advance(1ms);
    REQUIRE(triggers == 2);
    ticker.interval = 5;
    REQUIRE(triggers == 2);
    REQUIRE(*ticker.running);
}

TEST_CASE(
    "One-shot timers default to one second and keep their running binding",
    "[runtime][timer]")
{
    runtime host;
    property<bool> armed{false};
    timer shutter{host};
    shutter.running = BIND_EQ(armed);
    int triggers = 0;
    shutter.triggered += [&] { ++triggers; };

    REQUIRE(*shutter.interval == 1000);
    armed = true;
    host.advance(999ms);
    REQUIRE(triggers == 0);
    host.advance(1ms);
    REQUIRE(triggers == 1);
    REQUIRE_FALSE(shutter.running);

    armed = false;
    armed = true;
    REQUIRE(shutter.running);
    shutter.stop();
    armed = false;
    armed = true;
    REQUIRE(shutter.running);

    host.advance(500ms);
    std::vector<bool> states;
    shutter.running.value_changed() +=
        [&](bool running) { states.push_back(running); };
    shutter.restart();
    REQUIRE(states == std::vector<bool>{false, true});
    REQUIRE(host.state().next_timer == 1000ms);
    armed = false;
    REQUIRE_FALSE(host.state().next_timer);

    shutter.start();
    armed = true;
    armed = false;
    REQUIRE_FALSE(shutter.running);
    host.advance(2s);
    REQUIRE(triggers == 1);
}

TEST_CASE("Timer publishes running and triggered in QML order",
          "[runtime][timer]")
{
    runtime host;
    timer ticker{host};
    ticker.interval = 20;
    ticker.triggered_on_start = true;
    std::vector<std::string> events;
    ticker.running.value_changed() += [&](bool running) {
        events.emplace_back(running ? "running:true" : "running:false");
    };
    ticker.triggered += [&] {
        events.emplace_back(ticker.running ? "triggered:true"
                                           : "triggered:false");
    };

    ticker.start();
    REQUIRE(events == std::vector<std::string>{"running:true"});

    SECTION("start signal precedes timeout without shifting the deadline")
    {
        host.advance(1ms);
        REQUIRE(events ==
                std::vector<std::string>{"running:true", "triggered:true"});
        REQUIRE(host.state().next_timer == 19ms);
        host.advance(19ms);
        REQUIRE(events ==
                std::vector<std::string>{"running:true", "triggered:true",
                                         "triggered:false", "running:false"});
    }

    SECTION("restart publishes both running changes before the start signal")
    {
        host.advance(6ms);
        events.clear();
        ticker.restart();
        REQUIRE(events ==
                std::vector<std::string>{"running:false", "running:true"});
        host.advance(1ms);
        REQUIRE(events == std::vector<std::string>{"running:false",
                                                   "running:true",
                                                   "triggered:true"});
        REQUIRE(host.state().next_timer == 19ms);
        host.advance(19ms);
        REQUIRE(events == std::vector<std::string>{
                              "running:false", "running:true", "triggered:true",
                              "triggered:false", "running:false"});
    }

    SECTION("stop cancels the queued start signal")
    {
        ticker.stop();
        host.advance(20ms);
        REQUIRE(events ==
                std::vector<std::string>{"running:true", "running:false"});
        REQUIRE_FALSE(host.state().next_timer);
    }

    SECTION("both triggers are due in the same runtime step")
    {
        ticker.interval = 1;
        host.advance(1ms);
        REQUIRE(events ==
                std::vector<std::string>{"running:true", "triggered:true",
                                         "triggered:false", "running:false"});
    }
}

TEST_CASE("A timer can be destroyed by its state changes", "[runtime][timer]")
{
    runtime host;
    auto ticker = std::make_unique<timer>(host);
    SECTION("during restart")
    {
        ticker->start();
        ticker->running.value_changed() += [&] { ticker.reset(); };
        ticker->restart();
    }
    SECTION("during one-shot completion")
    {
        ticker->start();
        ticker->running.value_changed() += [&] { ticker.reset(); };
        host.advance(1s);
    }
    SECTION("at the first trigger")
    {
        ticker->triggered_on_start = true;
        ticker->triggered += [&] { ticker.reset(); };
        ticker->start();
        REQUIRE(ticker);
        host.advance(1ms);
    }
    SECTION("at the one-shot trigger")
    {
        ticker->triggered += [&] { ticker.reset(); };
        ticker->start();
        host.advance(1s);
    }
    REQUIRE_FALSE(ticker);
    REQUIRE_FALSE(host.state().next_timer);
}

TEST_CASE("Background work completes on the owner thread", "[runtime][tasks]")
{
    runtime host;
    std::atomic<int> wakes{0};
    host.set_background_wake([&] { ++wakes; });
    const auto owner = std::this_thread::get_id();
    auto result = std::make_shared<std::atomic<int>>(0);
    std::thread::id completion_thread;
    int completions = 0;
    auto handle = host.run_in_background(
        [result](const task_cancellation&) { result->store(42); },
        [&] {
            completion_thread = std::this_thread::get_id();
            ++completions;
        });
    REQUIRE(host.pending_background_tasks() == 1);
    for (int attempt = 0; attempt < 500 && completions == 0; ++attempt)
    {
        host.advance(0ms);
        std::this_thread::sleep_for(1ms);
    }
    REQUIRE(completions == 1);
    REQUIRE(result->load() == 42);
    REQUIRE(completion_thread == owner);
    REQUIRE_FALSE(handle.pending());
    REQUIRE(host.pending_background_tasks() == 0);
    REQUIRE(wakes.load() >= 1);
}

TEST_CASE("Cancelled, failing and orphaned background tasks are contained",
          "[runtime][tasks]")
{
    std::vector<diagnostic> reports;
    auto previous = set_diagnostic_handler(
        [&](const diagnostic& value) { reports.push_back(value); });
    {
        runtime host;
        int completions = 0;
        auto cancelled = host.run_in_background(
            [](const task_cancellation& cancellation) {
                while (!cancellation.requested())
                {
                    std::this_thread::sleep_for(1ms);
                }
            },
            [&] { ++completions; });
        cancelled.cancel();
        host.run_in_background(
            [](const task_cancellation&) {
                throw std::runtime_error{"decode failed"};
            },
            [&] { ++completions; });
        for (int attempt = 0;
             attempt < 500 && host.pending_background_tasks() > 0; ++attempt)
        {
            host.advance(0ms);
            std::this_thread::sleep_for(1ms);
        }
        REQUIRE(host.pending_background_tasks() == 0);
        REQUIRE(completions == 0);
        REQUIRE(reports.size() == 1);
        REQUIRE(reports[0].message == "Background task failed: decode failed");

        // Destroying the runtime with work in flight drops its completion.
        host.run_in_background(
            [](const task_cancellation&) { std::this_thread::sleep_for(20ms); },
            [&] { ++completions; });
    }
    std::this_thread::sleep_for(40ms);
    set_diagnostic_handler(std::move(previous));
}

TEST_CASE("Posted tasks run on the owner thread in order", "[runtime]")
{
    std::vector<int> order;
    std::thread::id ran_on;
    std::atomic<int> wakes{};
    runtime host;
    host.set_background_wake([&] { ++wakes; });
    std::thread{[&] {
        host.post([&] {
            ran_on = std::this_thread::get_id();
            order.push_back(1);
            host.post([&] { order.push_back(3); });
        });
        host.post([&] { order.push_back(2); });
    }}.join();
    REQUIRE(wakes == 2);
    REQUIRE(order.empty());
    REQUIRE(host.state().next_timer == std::chrono::milliseconds{0});
    REQUIRE(host.pending_background_tasks() == 0);
    host.advance(0ms);
    REQUIRE(order == std::vector{1, 2});
    REQUIRE(ran_on == std::this_thread::get_id());
    host.advance(0ms);
    REQUIRE(order == std::vector{1, 2, 3});
}

TEST_CASE("Tasks posted to a destroyed runtime are dropped", "[runtime]")
{
    struct posts_when_destroyed
    {
        runtime* host;
        ~posts_when_destroyed()
        {
            host->post([] {});
        }
    };
    int runs{};
    {
        runtime host;
        auto state = std::make_shared<posts_when_destroyed>(&host);
        host.post([&runs, state] { ++runs; });
    }
    REQUIRE(runs == 0);
}

namespace circle {
struct application_test_access
{
    static void send(application& app, SDL_EventType type)
    {
        gfx::event ev{};
        ev.type = type;
        app.handle_sdl_event(ev);
    }
};
} // namespace circle

TEST_CASE("Application state follows platform lifecycle events", "[runtime]")
{
    application app;
    REQUIRE(*app.application_state == application_state::active);
    application_test_access::send(app, SDL_EVENT_WILL_ENTER_BACKGROUND);
    REQUIRE(*app.application_state == application_state::inactive);
    application_test_access::send(app, SDL_EVENT_DID_ENTER_BACKGROUND);
    REQUIRE(*app.application_state == application_state::suspended);
    application_test_access::send(app, SDL_EVENT_DID_ENTER_FOREGROUND);
    REQUIRE(*app.application_state == application_state::active);
    application_test_access::send(app, SDL_EVENT_WINDOW_FOCUS_LOST);
    REQUIRE(*app.application_state == application_state::inactive);
}

TEST_CASE("Timers may outlive their runtime")
{
    circle::ptr<circle::timer> idle;
    circle::ptr<circle::timer> running;
    {
        circle::runtime host;
        idle = circle::make_ptr<circle::timer>(host);
        running = circle::make_ptr<circle::timer>(host);
        running->interval = 10;
        running->start();
    }
    REQUIRE_NOTHROW(idle.reset());
    REQUIRE_NOTHROW(running.reset());
}

TEST_CASE("Repeating timers keep their period across coarse frames like Qt")
{
    circle::runtime host;
    circle::timer ticker{host};
    ticker.interval = 100;
    ticker.repeat = true;
    int fired = 0;
    ticker.triggered.connect([&] { ++fired; });
    ticker.start();
    for (int frame = 0; frame < 63; ++frame)
    {
        host.advance(std::chrono::milliseconds{16});
    }
    REQUIRE(fired == 10);
}
