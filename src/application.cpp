#include <circle/application.hpp>

#include <circle/sdl_input_adapter.hpp>
#include <circle/window.hpp>

#include "private/gfx.hpp"

#include <algorithm>
#include <cassert>
#include <limits>

#ifdef __EMSCRIPTEN__
#    include <emscripten/emscripten.h>
#endif

namespace circle {

namespace {
bool& application_alive_guard()
{
    static bool guard{};
    return guard;
}
} // namespace

application_base::application_base(application_options options)
    : owns_sdl_{options.sdl == sdl_ownership::initialize_and_quit}
{
    auto& guard = application_alive_guard();
    assert(!guard);

    gfx::init_engine(owns_sdl_);
    if (!detail::register_circle_events())
    {
        gfx::destroy_engine(owns_sdl_);
        throw "Initialization error: unable to register events";
    }

    guard = true;
}

application_base::~application_base()
{
    gfx::destroy_engine(owns_sdl_);
    application_alive_guard() = false;
}

application::application(application_options options)
    : application_base{options}, runtime{}
{
    wake_connection_ = wake_requested.connect([this] {
        event wake;
        wake.type = event_type::user;
        post_event(std::move(wake));
    });
    continuous_connection_ = continuous_render_changed.connect(
        [this](bool enabled) { set_vsync(enabled); });
    // SDL_PushEvent is safe from worker threads and ends SDL_WaitEvent.
    set_background_wake([] {
        gfx::event ready{};
        ready.type = SDL_EVENT_USER;
        gfx::event_push(ready);
    });
    last_step_ = std::chrono::steady_clock::now();
}

application::~application()
{
    wake_connection_.disconnect();
    continuous_connection_.disconnect();
}

application* application::current()
{
    return dynamic_cast<application*>(runtime::current());
}

int application::exec()
{
    executing_ = true;
#ifdef __EMSCRIPTEN__
    // The browser owns the event loop: frames run from requestAnimationFrame
    // and this call never returns. Unwinding out of main() leaves its locals
    // (this application and its windows) alive, without destroying them.
    emscripten_set_main_loop_arg(
        [](void* instance) {
            auto& self = *static_cast<application*>(instance);
            self.process_frame(false);
            if (self.quit_)
            {
                emscripten_cancel_main_loop();
                emscripten_async_call([](void*) { emscripten_force_exit(0); },
                                      nullptr, 0);
            }
        },
        this, 0, true);
#else
    while (!quit_)
    {
        process_frame(true);
    }
    quit_ = false;
    executing_ = false;
#endif
    return 0;
}

void application::process_frame(bool wait_for_event)
{
    auto runtime_state = state();
    gfx::event ev;
    if (!runtime_state.continuous_frames && wait_for_event)
    {
        if (runtime_state.next_timer)
        {
            const auto timeout =
                std::clamp<std::int64_t>(runtime_state.next_timer->count(), 0,
                                         std::numeric_limits<int>::max());
            if (gfx::event_wait_timeout(ev, static_cast<int>(timeout)))
            {
                handle_sdl_event(ev);
            }
        }
        else
        {
            gfx::event_wait(ev);
            handle_sdl_event(ev);
        }
    }
    while (gfx::event_poll(ev))
    {
        handle_sdl_event(ev);
    }
#ifdef __EMSCRIPTEN__
    // SDL maps a swap interval of 0 (SDL_CreateRenderer's default, applied on
    // the first event pump) to setTimeout scheduling. Restore it before
    // timers and animations run, since the runtime clock may fire them in
    // the same frame.
    int timing_mode{}, timing_value{};
    emscripten_get_main_loop_timing(&timing_mode, &timing_value);
    if (timing_mode != EM_TIMING_RAF || timing_value != 1)
    {
        emscripten_set_main_loop_timing(EM_TIMING_RAF, 1);
    }
#endif

    const auto now = std::chrono::steady_clock::now();
    runtime_state = advance(now - last_step_);
    last_step_ = now;

    if (runtime_state.continuous_frames)
    {
        before_frame();
        for (auto* window : windows_)
        {
            window->redraw();
        }
    }
    else
    {
        for (auto* window : windows_)
        {
            window->render_if_dirty();
        }
    }
}

void application::quit()
{
    gfx::event ev{};
    ev.type = SDL_EVENT_QUIT;
    gfx::event_push(ev);
}

bool application::post_event(event ev)
{
    auto sdl_ev = to_sdl_event(ev);
    return SDL_PushEvent(&sdl_ev);
}

void application::set_vsync(bool enabled)
{
    if (!windows_.empty())
    {
        windows_.front()->set_vsync(enabled);
    }
}

void application::handle_sdl_event(const gfx::event& ev)
{
    switch (ev.type)
    {
    case SDL_EVENT_QUIT:
        quit_ = quit_ || close_windows();
        break;
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        application_state.set(circle::application_state::inactive);
        break;
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        // Touches in flight never finish once the platform suspends us.
        for (auto* window : windows_)
        {
            window->cancel_pointer_sequence();
        }
        application_state.set(circle::application_state::suspended);
        break;
    case SDL_EVENT_WILL_ENTER_FOREGROUND:
        application_state.set(circle::application_state::inactive);
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        application_state.set(circle::application_state::active);
        for (auto* window : windows_)
        {
            window->request_update();
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        application_state.set(circle::application_state::active);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (*application_state == circle::application_state::active)
        {
            application_state.set(circle::application_state::inactive);
        }
        break;
    case SDL_EVENT_LOW_MEMORY:
        images().clear();
        break;
    default:
        break;
    }

    // A handler may destroy or open windows.
    const auto windows = windows_;
    for (auto* window : windows)
    {
        if (has_window(window))
        {
            window->handle_sdl_event(ev);
        }
    }
}

bool application::has_window(const window* candidate) const
{
    return std::ranges::find(windows_, candidate) != windows_.end();
}

bool application::close_windows()
{
    const auto windows = windows_;
    return std::ranges::all_of(windows, [this](auto* window) {
        return !has_window(window) || window->close();
    });
}

void application::window_closed()
{
    const bool any_visible = std::ranges::any_of(windows_, [](auto* window) {
        return *window->visibility != window_visibility::hidden;
    });
    if (!executing_ || any_visible)
    {
        return;
    }
    last_window_closed();
    if (quit_on_last_window_closed)
    {
        quit();
    }
}

} // namespace circle
