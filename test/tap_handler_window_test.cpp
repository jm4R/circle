#include <circle/application.hpp>
#include <circle/item.hpp>
#include <circle/mouse_area.hpp>
#include <circle/tap_handler.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

#include <cstdio>
#include <cstdlib>

namespace {

void require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

SDL_WindowID only_window_id()
{
    int count{};
    SDL_Window** windows = SDL_GetWindows(&count);
    require(windows && count == 1, "Could not identify the SDL window");
    const auto result = SDL_GetWindowID(windows[0]);
    SDL_free(windows);
    return result;
}

void post_button(SDL_WindowID window, Uint32 type, float x, float y)
{
    SDL_Event value{};
    value.type = type;
    value.button.windowID = window;
    value.button.button = SDL_BUTTON_LEFT;
    value.button.x = x;
    value.button.y = y;
    require(SDL_PushEvent(&value), "Could not post a mouse button event");
}

void post_motion(SDL_WindowID window, float x, float y)
{
    SDL_Event value{};
    value.type = SDL_EVENT_MOUSE_MOTION;
    value.motion.windowID = window;
    value.motion.state = SDL_BUTTON_LMASK;
    value.motion.x = x;
    value.motion.y = y;
    require(SDL_PushEvent(&value), "Could not post mouse motion");
}

circle::ptr<circle::item> make_area(circle::window& window, float x,
                                    float y)
{
    auto result = circle::make_ptr<circle::item>();
    result->x = x;
    result->y = y;
    result->width = 100;
    result->height = 80;
    window.content_item->add(circle::item::tracking_from(result.get()));
    return result;
}

} // namespace

int main()
{
    using namespace circle;

    application application;
    window window{320, 240};
    const auto window_id = only_window_id();

    auto mouse = make_ptr<mouse_area>();
    mouse->width = 100;
    mouse->height = 80;
    window.content_item->add(item::tracking_from(mouse.get()));
    int mouse_clicks{};
    mouse->clicked.connect([&] { ++mouse_clicks; });

    auto basic_area = make_area(window, 0, 0);
    auto basic = make_ptr<tap_handler>(*basic_area);
    int taps{};
    int singles{};
    int doubles{};
    int basic_cancels{};
    handler_point last_tap;
    basic->tapped.connect([&](const auto& value) {
        ++taps;
        last_tap = value;
    });
    basic->single_tapped.connect([&] { ++singles; });
    basic->double_tapped.connect([&] { ++doubles; });
    basic->canceled.connect([&] { ++basic_cancels; });

    auto release_area = make_area(window, 120, 0);
    auto release = make_ptr<tap_handler>(*release_area);
    release->gesture_policy =
        tap_handler::gesture_policy_t::release_within_bounds;
    int release_taps{};
    int release_activations{};
    release->tapped.connect([&] { ++release_taps; });
    release->active.value_changed().connect([&] {
        if (*release->active)
            ++release_activations;
    });

    auto within_area = make_area(window, 120, 110);
    auto within = make_ptr<tap_handler>(*within_area);
    within->gesture_policy = tap_handler::gesture_policy_t::within_bounds;
    int within_taps{};
    int within_cancels{};
    within->tapped.connect([&] { ++within_taps; });
    within->canceled.connect([&] { ++within_cancels; });

    auto long_area = make_area(window, 0, 110);
    auto held = make_ptr<tap_handler>(*long_area);
    held->long_press_threshold = 0.01f;
    int long_presses{};
    int long_taps{};
    held->long_pressed.connect([&] { ++long_presses; });
    held->tapped.connect([&] { ++long_taps; });

    post_motion(window_id, 20, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 20, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 22, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 22, 20);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20);
    post_motion(window_id, 50, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 50, 20);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 140, 20);
    post_motion(window_id, 280, 20);
    post_motion(window_id, 150, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 150, 20);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 140, 130);
    post_motion(window_id, 280, 130);
    post_motion(window_id, 150, 130);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 150, 130);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 130);

    timer finish;
    finish.interval = 50;
    finish.repeat = false;
    finish.triggered.connect([&] {
        post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 20, 130);
        application.quit();
    });
    finish.start();
    application.exec();

    require(taps == 2 && singles == 1 && doubles == 1,
            "Tap and double-tap signals did not match the tap sequence");
    require(*basic->tap_count == 2,
            "tap_count did not preserve the double-tap count");
    require(last_tap.position.x == 22 && last_tap.position.y == 20,
            "Tap point was not mapped into parent coordinates");
    require(*basic->point == handler_point{} && !*basic->pressed &&
                *basic->time_held < 0,
            "TapHandler did not reset its idle read-only properties");
    require(basic_cancels == 1,
            "DragThreshold did not cancel excessive movement");
    require(mouse_clicks == 3,
            "Passive TapHandler blocked the existing MouseArea");

    require(release_taps == 1 && release_activations == 1,
            "ReleaseWithinBounds did not retain its exclusive gesture");
    require(within_taps == 0 && within_cancels == 1,
            "WithinBounds did not cancel after leaving the item");

    require(long_presses == 1 && long_taps == 0,
            "Long press was not distinguished from a tap");
    require(!*held->pressed && *held->time_held < 0,
            "Long-press handler remained pressed after release");

    std::puts("Tap handler checks passed");
}
