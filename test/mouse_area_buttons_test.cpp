#include <circle/mouse_area.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>
#include <chrono>
#include <vector>

using namespace circle;

namespace {
void send_button(scene& view, pointer_event_type type, mouse_button button,
                 mouse_buttons held)
{
    pointer_event event;
    event.type = type;
    event.position = {20, 30};
    event.button = button;
    event.buttons = held;
    view.send_pointer_event(event);
}
} // namespace

TEST_CASE("MouseArea releases each accepted button independently",
          "[input][mouse-buttons]")
{
    runtime host;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    area->accepted_buttons = mouse_buttons::left | mouse_buttons::right;
    std::vector<mouse_event> releases, clicks;
    area->released += [&](mouse_event& event) { releases.push_back(event); };
    area->clicked += [&](mouse_event& event) { clicks.push_back(event); };
    const bool left_first = GENERATE(true, false);
    const auto first = left_first ? mouse_button::left : mouse_button::right;
    const auto second = left_first ? mouse_button::right : mouse_button::left;
    const auto first_mask =
        left_first ? mouse_buttons::left : mouse_buttons::right;
    const auto second_mask =
        left_first ? mouse_buttons::right : mouse_buttons::left;
    send_button(view, pointer_event_type::press, first, first_mask);
    send_button(view, pointer_event_type::press, second,
                mouse_buttons::left | mouse_buttons::right);
    send_button(view, pointer_event_type::release, first, second_mask);
    REQUIRE(area->pressed);
    REQUIRE(area->contains_press);
    REQUIRE(releases.size() == 1);
    REQUIRE(clicks.size() == 1);
    REQUIRE(releases[0].button == first);
    REQUIRE(releases[0].buttons == second_mask);
    REQUIRE(clicks[0].button == first);
    send_button(view, pointer_event_type::release, second, mouse_buttons::none);
    REQUIRE_FALSE(area->pressed);
    REQUIRE_FALSE(area->contains_press);
    REQUIRE(releases.size() == 2);
    REQUIRE(clicks.size() == 2);
    REQUIRE(releases[1].button == second);
    REQUIRE(clicks[1].button == second);
}

TEST_CASE("MouseArea ignores buttons outside its accepted sequence",
          "[input][mouse-buttons]")
{
    runtime host;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    int presses = 0, releases = 0, clicks = 0;
    mouse_event last;
    area->pressed_changed += [&](mouse_event&) { ++presses; };
    area->released += [&](mouse_event& event) {
        ++releases;
        last = event;
    };
    area->clicked += [&](mouse_event& event) {
        ++clicks;
        last = event;
    };
    send_button(view, pointer_event_type::press, mouse_button::left,
                mouse_buttons::left);
    send_button(view, pointer_event_type::press, mouse_button::right,
                mouse_buttons::left | mouse_buttons::right);
    send_button(view, pointer_event_type::release, mouse_button::left,
                mouse_buttons::right);
    REQUIRE_FALSE(area->pressed);
    REQUIRE_FALSE(area->contains_press);
    REQUIRE(presses == 1);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 1);
    REQUIRE(last.button == mouse_button::left);
    REQUIRE(last.buttons == mouse_buttons::right);
    send_button(view, pointer_event_type::release, mouse_button::right,
                mouse_buttons::none);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 1);
}

TEST_CASE("MouseArea clears the sequence when a secondary press is rejected",
          "[input][mouse-buttons]")
{
    runtime host;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    area->accepted_buttons = mouse_buttons::left | mouse_buttons::right;
    int releases = 0, clicks = 0, holds = 0, cancels = 0;
    area->pressed_changed += [](mouse_event& event) {
        event.accepted = event.button != mouse_button::right;
    };
    area->released += [&](mouse_event&) { ++releases; };
    area->clicked += [&](mouse_event&) { ++clicks; };
    area->press_and_hold += [&](mouse_event&) { ++holds; };
    area->canceled += [&] { ++cancels; };
    send_button(view, pointer_event_type::press, mouse_button::left,
                mouse_buttons::left);
    send_button(view, pointer_event_type::press, mouse_button::right,
                mouse_buttons::left | mouse_buttons::right);
    REQUIRE_FALSE(area->pressed);
    REQUIRE_FALSE(area->contains_press);
    REQUIRE_FALSE(area->contains_mouse);
    host.advance(std::chrono::milliseconds{1000});
    REQUIRE(holds == 0);
    send_button(view, pointer_event_type::release, mouse_button::right,
                mouse_buttons::left);
    send_button(view, pointer_event_type::release, mouse_button::left,
                mouse_buttons::none);
    REQUIRE(releases == 0);
    REQUIRE(clicks == 0);
    REQUIRE(cancels == 0);
    REQUIRE_FALSE(area->pressed);
    send_button(view, pointer_event_type::press, mouse_button::left,
                mouse_buttons::left);
    send_button(view, pointer_event_type::release, mouse_button::left,
                mouse_buttons::none);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 1);
}

TEST_CASE("Canceling MouseArea from released suppresses a pending click",
          "[input][mouse-buttons]")
{
    runtime host;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    area->accepted_buttons = mouse_buttons::left | mouse_buttons::right;
    int clicks = 0;
    area->released += [&](mouse_event&) { view.cancel_pointer_sequence(); };
    area->clicked += [&](mouse_event&) { ++clicks; };
    send_button(view, pointer_event_type::press, mouse_button::left,
                mouse_buttons::left);
    send_button(view, pointer_event_type::press, mouse_button::right,
                mouse_buttons::left | mouse_buttons::right);
    send_button(view, pointer_event_type::release, mouse_button::left,
                mouse_buttons::right);
    REQUIRE_FALSE(area->pressed);
    REQUIRE_FALSE(area->contains_press);
    REQUIRE(clicks == 0);
}

TEST_CASE("MouseArea pressed handler observes the current press state",
          "[input][mouse-buttons]")
{
    runtime host;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    const bool reject = GENERATE(false, true);
    bool pressed_during = false, inside_during = false;
    area->pressed_changed += [&](mouse_event& event) {
        pressed_during = *area->pressed;
        inside_during = *area->contains_press;
        event.accepted = !reject;
    };
    send_button(view, pointer_event_type::press, mouse_button::left,
                mouse_buttons::left);
    REQUIRE(pressed_during);
    REQUIRE(inside_during);
    REQUIRE(*area->pressed == !reject);
    REQUIRE(*area->contains_press == !reject);
    if (reject)
    {
        REQUIRE_FALSE(area->contains_mouse);
    }
}

TEST_CASE("MouseArea notifies press state after its payload handlers",
          "[input][mouse-buttons]")
{
    runtime host;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    std::string order;
    area->pressed_changed += [&](mouse_event&) {
        REQUIRE(area->pressed);
        REQUIRE(area->contains_press);
        order += "S";
    };
    area->pressed.value_changed() +=
        [&](bool pressed) { order += pressed ? "P" : "p"; };
    area->released += [&](mouse_event&) {
        REQUIRE_FALSE(area->pressed);
        REQUIRE_FALSE(area->contains_press);
        order += "R";
    };
    area->clicked += [&](mouse_event&) { order += "C"; };
    send_button(view, pointer_event_type::press, mouse_button::left,
                mouse_buttons::left);
    send_button(view, pointer_event_type::release, mouse_button::left,
                mouse_buttons::none);
    REQUIRE(order == "SPRpC");
}
