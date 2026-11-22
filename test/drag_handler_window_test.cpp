#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/drag_handler.hpp>
#include <circle/item.hpp>
#include <circle/tap_handler.hpp>
#include <circle/window.hpp>

#include "private/gfx.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>

namespace {

void require(bool condition, const char* message)
{
    INFO(message);
    REQUIRE(condition);
}

SDL_WindowID only_window_id()
{
    const auto windows = circle::gfx::window_ids();
    require(windows.size() == 1, "Could not identify the SDL window");
    return windows.front();
}

void post_button(SDL_WindowID window, Uint32 type, float x, float y)
{
    SDL_Event value{};
    value.type = type;
    value.button.windowID = window;
    value.button.button = SDL_BUTTON_LEFT;
    value.button.x = x;
    value.button.y = y;
    require(circle::gfx::event_push(value),
            "Could not post a mouse button event");
}

void post_motion(SDL_WindowID window, float x, float y)
{
    SDL_Event value{};
    value.type = SDL_EVENT_MOUSE_MOTION;
    value.motion.windowID = window;
    value.motion.state = SDL_BUTTON_LMASK;
    value.motion.x = x;
    value.motion.y = y;
    require(circle::gfx::event_push(value), "Could not post mouse motion");
}

circle::ptr<circle::item> make_area(circle::window& window, float x,
                                    float y, float width = 100,
                                    float height = 80)
{
    auto result = circle::make_ptr<circle::item>();
    result->x = x;
    result->y = y;
    result->width = width;
    result->height = height;
    window.content_item->add(circle::item::tracking_from(result.get()));
    return result;
}

bool same_point(circle::point value, float x, float y)
{
    return value.x == x && value.y == y;
}

} // namespace

TEST_CASE("Drag handler gesture routing and coordinate-space checks")
{
    using namespace circle;

    application application;
    window window{360, 260};
    const auto window_id = only_window_id();

    auto basic_area = make_area(window, 0, 0);
    auto tap = make_ptr<tap_handler>(*basic_area);
    tap->long_press_threshold = 0;
    auto drag = make_ptr<drag_handler>(*basic_area);
    int taps{};
    int tap_cancels{};
    int drag_activations{};
    unit x_delta_sum{};
    tap->tapped.connect([&] { ++taps; });
    tap->canceled.connect([&] { ++tap_cancels; });
    drag->active.value_changed().connect([&] {
        if (*drag->active)
            ++drag_activations;
    });
    drag->x_axis.active_value_changed.connect(
        [&](unit delta) { x_delta_sum += delta; });

    auto constrained_area = make_area(window, 120, 0);
    auto constrained_drag =
        make_ptr<drag_handler>(*constrained_area);
    constrained_drag->x_axis.maximum = 150;
    constrained_drag->y_axis.enabled = false;

    auto free_area = make_area(window, 0, 120);
    auto free_drag = make_ptr<drag_handler>(*free_area);
    free_drag->target = item_ptr{};

    auto snap_area = make_area(window, 120, 120, 180, 100);
    auto snap_target = make_ptr<item>();
    snap_target->x = 10;
    snap_target->y = 10;
    snap_target->width = 20;
    snap_target->height = 20;
    snap_area->add(item::tracking_from(snap_target.get()));
    auto snap_drag = make_ptr<drag_handler>(*snap_area);
    snap_drag->target = item::tracking_from(snap_target.get());
    snap_drag->snap_mode = drag_handler::snap_mode_t::snap_always;

    auto scaled_container = make_area(window, 250, 0, 50, 50);
    scaled_container->scale = 2;
    auto scaled_target = make_ptr<item>();
    scaled_target->width = 20;
    scaled_target->height = 20;
    scaled_container->add(item::tracking_from(scaled_target.get()));
    auto scaled_drag = make_ptr<drag_handler>(*scaled_target);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 20, 20);

    // As in Qt Quick, the translation counts from the press (20), not from
    // where the drag threshold was crossed.
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20);
    post_motion(window_id, 25, 20);
    post_motion(window_id, 40, 20);
    post_motion(window_id, 45, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 50, 20);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 140, 20);
    post_motion(window_id, 160, 20);
    post_motion(window_id, 200, 80);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 220, 100);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 140);
    post_motion(window_id, 40, 140);
    post_motion(window_id, 70, 170);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 80, 180);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 200, 170);
    post_motion(window_id, 215, 170);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 215, 170);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 260, 5);
    post_motion(window_id, 280, 5);
    post_motion(window_id, 300, 5);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 320, 5);

    application.quit();
    application.exec();

    require(taps == 1 && tap_cancels == 1,
            "TapHandler did not cooperate with DragHandler");
    require(drag_activations == 1 && !*drag->active,
            "DragHandler active state did not bracket the drag");
    require(*basic_area->x == 30 && *basic_area->y == 0,
            "Default target did not follow the pointer");
    require(same_point(*drag->active_translation, 30, 0) &&
                same_point(*drag->persistent_translation, 30, 0),
            "Drag translations did not retain the completed gesture");
    require(*drag->x_axis.active_value == 30 &&
                x_delta_sum == 30,
            "x_axis active value or delta signal was incorrect");
    require(*drag->centroid == handler_point{},
            "Drag centroid did not reset after release");

    require(*constrained_area->x == 150 &&
                *constrained_area->y == 0,
            "Axis constraint or disabled y axis was ignored");
    require(same_point(*constrained_drag->active_translation, 30, 0),
            "Constrained active translation was incorrect");

    require(*free_area->x == 0 && *free_area->y == 120,
            "target=null unexpectedly moved the handler parent");
    require(same_point(*free_drag->persistent_translation, 60, 40),
            "target=null did not expose the drag translation");

    require(*snap_target->x == 85 && *snap_target->y == 40,
            "snap_always did not center the target on activation");

    require(*scaled_target->x == 30 && *scaled_target->y == 0,
            "Ancestor transform distorted the target-space drag delta");
}
