#include <catch2/catch.hpp>

#include <circle/application.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include "private/gfx.hpp"

#include <SDL3/SDL_events.h>

#include <memory>

namespace {

void request_close(SDL_WindowID id)
{
    SDL_Event event{};
    event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    event.window.windowID = id;
    REQUIRE(circle::gfx::event_push(event));
}

// Runs the application until it quits; a timer ends a run that would hang.
bool quits_by_itself(circle::application& app)
{
    bool timed_out{};
    circle::timer limit{app};
    limit.interval = 200;
    limit.triggered += [&] {
        timed_out = true;
        app.quit_on_last_window_closed = false;
        app.quit();
    };
    limit.start();
    app.exec();
    return !timed_out;
}

} // namespace

// The order and counts were measured with Qt Quick 6.10.

TEST_CASE("closing can be rejected and hides the window otherwise")
{
    circle::application app;
    circle::window window{100, 100};
    int requests{};
    bool accept{};
    window.closing += [&](circle::close_event& request) {
        REQUIRE(request.accepted);
        ++requests;
        request.accepted = accept;
    };
    REQUIRE(window.close());
    REQUIRE(requests == 0);

    window.show();
    REQUIRE_FALSE(window.close());
    REQUIRE(*window.visibility != circle::window_visibility::hidden);
    accept = true;
    REQUIRE(window.close());
    REQUIRE(*window.visibility == circle::window_visibility::hidden);
    REQUIRE(window.close());
    REQUIRE(requests == 2);
    window.show();
    REQUIRE(window.close());
    REQUIRE(requests == 3);
}

TEST_CASE("closing one of two windows keeps the application running")
{
    circle::application app;
    circle::window first{100, 100};
    const auto first_id = circle::gfx::window_ids().front();
    circle::window second{100, 100};
    int last_closed{};
    app.last_window_closed += [&] { ++last_closed; };
    first.show();
    second.show();
    request_close(first_id);
    bool still_running{};
    circle::timer later{app};
    later.interval = 20;
    later.triggered += [&] {
        still_running = true;
        REQUIRE(*first.visibility == circle::window_visibility::hidden);
        REQUIRE(*second.visibility != circle::window_visibility::hidden);
        second.close();
    };
    later.start();
    REQUIRE(quits_by_itself(app));
    REQUIRE(still_running);
    REQUIRE(last_closed == 1);
}

TEST_CASE("quit asks open windows and a rejected close cancels it")
{
    circle::application app;
    circle::window shown{100, 100};
    circle::window hidden{100, 100};
    shown.show();
    hidden.show();
    hidden.hide();
    int shown_requests{};
    int hidden_requests{};
    shown.closing += [&](circle::close_event& request) {
        request.accepted = ++shown_requests > 1;
    };
    hidden.closing += [&](circle::close_event&) { ++hidden_requests; };
    app.quit();
    circle::timer again{app};
    again.interval = 20;
    again.triggered += [&] {
        REQUIRE(shown_requests == 1);
        app.quit();
    };
    again.start();
    REQUIRE(quits_by_itself(app));
    REQUIRE(shown_requests == 2);
    REQUIRE(hidden_requests == 1);
}

TEST_CASE("hiding the last window or turning the flag off does not quit")
{
    circle::application app;
    circle::window window{100, 100};
    window.show();
    window.hide();
    REQUIRE_FALSE(quits_by_itself(app));
    window.show();
    window.close();
    REQUIRE_FALSE(quits_by_itself(app));
}

TEST_CASE("a window may be destroyed while it closes")
{
    circle::application app;
    auto window = std::make_unique<circle::window>(100, 100);
    circle::window other{100, 100};
    other.show();
    window->show();
    window->closing += [&](circle::close_event&) { window.reset(); };
    request_close(circle::gfx::window_ids().front());
    request_close(circle::gfx::window_ids().back());
    REQUIRE(quits_by_itself(app));
    REQUIRE_FALSE(window);
}
