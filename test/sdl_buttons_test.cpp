#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/sdl_input_adapter.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <catch2/catch.hpp>
#include <vector>

using namespace circle;

namespace {
void send_sdl_button(scene& view, bool down, Uint8 button, Uint32 device = 7)
{
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.which = device;
    event.button.button = button;
    event.button.x = 20;
    event.button.y = 30;
    send_sdl_input_event(view, event);
}
auto make_area(scene& view, std::vector<mouse_buttons>& masks)
{
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    area->accepted_buttons =
        mouse_buttons::left | mouse_buttons::right | mouse_buttons::middle;
    area->pressed_changed +=
        [&](mouse_event& event) { masks.push_back(event.buttons); };
    area->released +=
        [&](mouse_event& event) { masks.push_back(event.buttons); };
    return area;
}
} // namespace

TEST_CASE("SDL button payloads follow event order within a polled batch",
          "[input][sdl-buttons]")
{
    runtime host;
    scene view{100, 100};
    std::vector<mouse_buttons> masks;
    auto area = make_area(view, masks);
    send_sdl_button(view, true, SDL_BUTTON_LEFT);
    send_sdl_button(view, true, SDL_BUTTON_RIGHT);
    send_sdl_button(view, false, SDL_BUTTON_LEFT);
    send_sdl_button(view, false, SDL_BUTTON_RIGHT);
    REQUIRE(masks == std::vector<mouse_buttons>{
                         mouse_buttons::left,
                         mouse_buttons::left | mouse_buttons::right,
                         mouse_buttons::right, mouse_buttons::none});
    REQUIRE_FALSE(area->pressed);
}

TEST_CASE("SDL remembers held buttons even when their press was not consumed",
          "[input][sdl-buttons]")
{
    runtime host;
    scene view{100, 100};
    std::vector<mouse_buttons> masks;
    auto area = make_area(view, masks);
    area->accepted_buttons = mouse_buttons::right;
    send_sdl_button(view, true, SDL_BUTTON_LEFT);
    send_sdl_button(view, true, SDL_BUTTON_RIGHT);
    send_sdl_button(view, false, SDL_BUTTON_RIGHT);
    send_sdl_button(view, false, SDL_BUTTON_LEFT);
    REQUIRE(masks == std::vector<mouse_buttons>{mouse_buttons::left |
                                                    mouse_buttons::right,
                                                mouse_buttons::left});
}

TEST_CASE("SDL mouse button history is scoped to its scene and device",
          "[input][sdl-buttons]")
{
    runtime host;
    scene first{100, 100}, second{100, 100};
    std::vector<mouse_buttons> first_masks, second_masks;
    auto first_area = make_area(first, first_masks);
    auto second_area = make_area(second, second_masks);
    first_area->accepted_buttons = mouse_buttons::right;
    send_sdl_button(first, true, SDL_BUTTON_LEFT, 7);
    send_sdl_button(first, true, SDL_BUTTON_LEFT, 8);
    send_sdl_button(second, true, SDL_BUTTON_RIGHT, 7);
    REQUIRE(second_masks == std::vector<mouse_buttons>{mouse_buttons::right});
    send_sdl_button(first, true, SDL_BUTTON_RIGHT, 7);
    REQUIRE(first_masks == std::vector<mouse_buttons>{mouse_buttons::left |
                                                      mouse_buttons::right});
    send_sdl_button(first, false, SDL_BUTTON_RIGHT, 7);
    send_sdl_button(first, false, SDL_BUTTON_LEFT, 7);
    send_sdl_button(first, true, SDL_BUTTON_RIGHT, 8);
    REQUIRE(first_masks.back() == (mouse_buttons::left | mouse_buttons::right));
}

TEST_CASE("Pointer cancellation clears SDL mouse history",
          "[input][sdl-buttons]")
{
    runtime host;
    scene view{100, 100};
    std::vector<mouse_buttons> masks;
    auto area = make_area(view, masks);
    send_sdl_button(view, true, SDL_BUTTON_LEFT);
    SECTION("All sequences")
    {
        view.cancel_pointer_sequence();
    }
    SECTION("One device")
    {
        pointer_event cancel;
        cancel.type = pointer_event_type::cancel;
        cancel.id = 7;
        view.send_pointer_event(cancel);
    }
    send_sdl_button(view, true, SDL_BUTTON_RIGHT);
    send_sdl_button(view, true, SDL_BUTTON_MIDDLE);
    REQUIRE(masks.back() == (mouse_buttons::right | mouse_buttons::middle));
}

TEST_CASE("Motion and neutral input provide authoritative mouse button state",
          "[input][sdl-buttons]")
{
    runtime host;
    scene view{100, 100};
    std::vector<mouse_buttons> masks;
    auto area = make_area(view, masks);
    SECTION("SDL motion")
    {
        SDL_Event motion{};
        motion.type = SDL_EVENT_MOUSE_MOTION;
        motion.motion.which = 7;
        motion.motion.x = 20;
        motion.motion.y = 30;
        motion.motion.state = SDL_BUTTON_LMASK | SDL_BUTTON_RMASK;
        send_sdl_input_event(view, motion);
        send_sdl_button(view, false, SDL_BUTTON_LEFT);
        send_sdl_button(view, true, SDL_BUTTON_MIDDLE);
        REQUIRE(masks.back() == (mouse_buttons::right | mouse_buttons::middle));
    }
    SECTION("Neutral press")
    {
        pointer_event press;
        press.type = pointer_event_type::press;
        press.position = {20, 30};
        press.button = mouse_button::left;
        press.buttons = mouse_buttons::left;
        press.id = 7;
        view.send_pointer_event(press);
        send_sdl_button(view, true, SDL_BUTTON_RIGHT);
        REQUIRE(masks.back() == (mouse_buttons::left | mouse_buttons::right));
    }
}
