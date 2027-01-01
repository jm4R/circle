#include "private/popup_panel.hpp"
#include <circle/controls/button.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/drag_handler.hpp>
#include <circle/flickable.hpp>
#include <circle/mouse_area.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/sdl_input_adapter.hpp>
#include <circle/shortcut.hpp>
#include <circle/tap_handler.hpp>
#include <circle/text_edit.hpp>
#include <circle/text_input.hpp>

#include <catch2/catch.hpp>
#include <chrono>
#include <functional>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pen.h>

using namespace circle;

TEST_CASE("Canceling a pointer sequence during press does not resurrect it",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    int holds = 0, clicks = 0, cancels = 0;
    area->canceled += [&] { ++cancels; };
    area->pressed_changed +=
        [&](mouse_event&) { view.cancel_pointer_sequence(); };
    area->press_and_hold += [&](mouse_event&) { ++holds; };
    area->clicked += [&](mouse_event&) { ++clicks; };
    pointer_event pointer;
    pointer.position = {20, 20};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    pointer.type = pointer_event_type::press;
    view.send_pointer_event(pointer);
    REQUIRE_FALSE(area->pressed);
    REQUIRE(cancels == 1);
    host_runtime.advance(std::chrono::milliseconds{1000});
    pointer.buttons = mouse_buttons::none;
    pointer.type = pointer_event_type::release;
    view.send_pointer_event(pointer);
    REQUIRE(holds == 0);
    REQUIRE(clicks == 0);
}

TEST_CASE("MouseArea composed gestures require an accepting handler",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = area->height = 100;
    int clicks = 0, presses = 0, releases = 0;
    area->clicked += [&](mouse_event&) { ++clicks; };
    area->pressed_changed += [&](mouse_event&) { ++presses; };
    area->released += [&](mouse_event&) { ++releases; };
    SECTION("without handlers") {}
    SECTION("disconnected handlers")
    {
        auto double_click = area->double_clicked.connect([](mouse_event&) {});
        auto hold = area->press_and_hold.connect([](mouse_event&) {});
        double_click.disconnect();
        hold.disconnect();
    }
    SECTION("rejected gestures")
    {
        area->double_clicked += [](mouse_event& ev) { ev.accepted = false; };
        area->press_and_hold += [](mouse_event& ev) { ev.accepted = false; };
    }
    pointer_event pointer;
    pointer.position = {20, 20};
    pointer.button = mouse_button::left;
    for (int count : {1, 2})
    {
        pointer.click_count = count;
        pointer.type = pointer_event_type::press;
        pointer.buttons = mouse_buttons::left;
        view.send_pointer_event(pointer);
        host_runtime.advance(std::chrono::milliseconds{800});
        pointer.type = pointer_event_type::release;
        pointer.buttons = mouse_buttons::none;
        view.send_pointer_event(pointer);
    }
    REQUIRE(clicks == 2);
    REQUIRE(presses == 2);
    REQUIRE(releases == 2);
}

TEST_CASE("Gesture release callbacks may destroy their target",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    SECTION("Button")
    {
        auto owner = make_ptr<button>();
        owner->width = owner->height = 80;
        view.content_item()->add(owner);
        owner->released += [&] { owner = nullptr; };
        pointer_event pointer;
        pointer.position = {20, 20};
        pointer.type = pointer_event_type::press;
        pointer.button = mouse_button::left;
        pointer.buttons = mouse_buttons::left;
        view.send_pointer_event(pointer);
        pointer.type = pointer_event_type::release;
        pointer.buttons = mouse_buttons::none;
        view.send_pointer_event(pointer);
        REQUIRE_FALSE(owner);
    }
    SECTION("MouseArea")
    {
        auto owner = make_ptr<mouse_area>();
        owner->width = owner->height = 80;
        view.content_item()->add(owner);
        owner->released += [&] { owner = nullptr; };
        pointer_event pointer;
        pointer.position = {20, 20};
        pointer.type = pointer_event_type::press;
        pointer.button = mouse_button::left;
        pointer.buttons = mouse_buttons::left;
        view.send_pointer_event(pointer);
        pointer.type = pointer_event_type::release;
        pointer.buttons = mouse_buttons::none;
        view.send_pointer_event(pointer);
        REQUIRE_FALSE(owner);
    }
}

TEST_CASE("MouseArea release hold double click and motion carry local events",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->x = 10;
    area->width = 100;
    area->height = 80;
    mouse_event last;
    int releases = 0, clicks = 0, holds = 0, doubles = 0, cancels = 0;
    area->released += [&](mouse_event& mouse) {
        last = mouse;
        ++releases;
    };
    area->clicked += [&](mouse_event& mouse) {
        last = mouse;
        ++clicks;
    };
    area->press_and_hold += [&](mouse_event& mouse) {
        last = mouse;
        ++holds;
    };
    area->double_clicked += [&](mouse_event& mouse) {
        last = mouse;
        ++doubles;
    };
    area->canceled += [&] { ++cancels; };
    pointer_event pointer;
    pointer.position = {25, 30};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    pointer.type = pointer_event_type::press;
    view.send_pointer_event(pointer);
    host_runtime.advance(std::chrono::milliseconds{800});
    REQUIRE(holds == 1);
    REQUIRE(last.x == 15);
    REQUIRE(last.was_held);
    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    view.send_pointer_event(pointer);
    REQUIRE(releases == 1);
    REQUIRE(clicks == 0);
    REQUIRE(last.was_held);
    pointer.type = pointer_event_type::press;
    pointer.buttons = mouse_buttons::left;
    pointer.click_count = 2;
    view.send_pointer_event(pointer);
    REQUIRE(doubles == 1);
    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    view.send_pointer_event(pointer);
    REQUIRE(releases == 2);
    REQUIRE(clicks == 0);
    pointer.type = pointer_event_type::press;
    pointer.buttons = mouse_buttons::left;
    pointer.click_count = 1;
    view.send_pointer_event(pointer);
    view.cancel_pointer_sequence();
    REQUIRE(cancels == 1);
    host_runtime.advance(std::chrono::milliseconds{1000});
    REQUIRE(holds == 1);
}

TEST_CASE("MouseArea drag respects transforms axes bounds and anchors",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{300, 200};
    auto parent = view.content_item()->add<item>();
    parent->width = parent->height = 100;
    parent->transform_origin = item::top_left;
    parent->scale = 2;
    auto target = parent->add<item>();
    auto area = parent->add<mouse_area>();
    area->width = area->height = 100;
    area->drag.target = target;
    area->drag.smoothed = false;
    area->drag.axis = mouse_area_drag::x_axis;
    area->drag.maximum_x = 25;
    int clicks = 0;
    area->clicked += [&] { ++clicks; };
    pointer_event pointer;
    pointer.position = {10, 10};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    pointer.type = pointer_event_type::press;
    view.send_pointer_event(pointer);
    pointer.type = pointer_event_type::move;
    pointer.position = {90, 50};
    view.send_pointer_event(pointer);
    REQUIRE(area->drag.active);
    REQUIRE(*target->x == Approx(25));
    REQUIRE(*target->y == Approx(0));
    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    view.send_pointer_event(pointer);
    REQUIRE_FALSE(area->drag.active);
    REQUIRE(clicks == 0);
}

namespace {

class input_probe : public item
{
public:
    int pointer_events{};
    int wheel_events{};
    int text_events{};
    int input_method_events{};
    event last_event;
    bool accept_events{};

    bool is_mouse_target() const override { return true; }

protected:
    void on_event(event& value) override
    {
        last_event = value;
        switch (value.type)
        {
        case event_type::pointer:
            ++pointer_events;
            value.pointer.accepted = accept_events;
            break;
        case event_type::wheel:
            ++wheel_events;
            value.wheel.accepted = accept_events;
            break;
        case event_type::text_input:
            ++text_events;
            value.text_input.accepted = accept_events;
            break;
        case event_type::input_method:
            ++input_method_events;
            value.input_method.accepted = accept_events;
            break;
        default:
            break;
        }
    }
};
class input_service_scene : public scene
{
public:
    input_service_scene(unit width, unit height) : scene{width, height}
    {
        install_services();
    }

    int starts{};
    int stops{};
    input_method_hints hints{};
    int area_updates{};
    rect input_area;
    std::string clipboard;
    std::function<void(std::string)> pending_clipboard_read;

    void install_services(bool asynchronous_clipboard = false)
    {
        circle::platform_services services;
        services.start_text_input = [this](input_method_hints value) {
            hints = value;
            ++starts;
        };
        services.stop_text_input = [this] { ++stops; };
        services.set_text_input_area = [this](rect area) {
            input_area = area;
            ++area_updates;
        };
        services.read_clipboard = [this] { return clipboard; };
        services.write_clipboard = [this](std::string_view text) {
            clipboard = text;
        };
        if (asynchronous_clipboard)
        {
            services.request_clipboard =
                [this](std::function<void(std::string)> receive) {
                    pending_clipboard_read = std::move(receive);
                };
        }
        set_platform_services(std::move(services));
    }
};

} // namespace

TEST_CASE("Scene accepts platform-neutral input", "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto probe = view.content_item()->add<input_probe>();
    probe->width = 200;
    probe->height = 100;
    probe->focus = true;
    probe->accept_events = true;

    pointer_event pointer;
    pointer.type = pointer_event_type::press;
    pointer.device = pointer_device_type::touch;
    pointer.id = 17;
    pointer.position = {25, 30};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    pointer.modifiers = key_modifiers::shift;
    pointer.pressure = 0.75f;
    pointer.timestamp = 123;
    view.send_pointer_event(pointer);
    REQUIRE(pointer.accepted);

    REQUIRE(probe->pointer_events == 1);
    REQUIRE(probe->last_event.pointer.id == 17);
    REQUIRE(probe->last_event.pointer.device == pointer_device_type::touch);
    REQUIRE(probe->last_event.pointer.position == (point{25, 30}));
    REQUIRE(probe->last_event.pointer.modifiers == key_modifiers::shift);
    REQUIRE(probe->last_event.pointer.pressure == Approx(0.75f));

    wheel_event wheel;
    wheel.position = {25, 30};
    wheel.pixel_delta = {4, -8};
    wheel.phase = wheel_phase::update;
    view.send_wheel_event(wheel);
    REQUIRE(wheel.accepted);
    REQUIRE(probe->wheel_events == 1);
    REQUIRE(probe->last_event.wheel.pixel_delta == (point{4, -8}));

    text_input_event text{"Zażółć"};
    view.send_text_input_event(text);
    REQUIRE(text.accepted);
    REQUIRE(probe->text_events == 1);
    REQUIRE(probe->last_event.text_input.text == "Zażółć");

    input_method_event composition{"ź", 0, 1};
    view.send_input_method_event(composition);
    REQUIRE(composition.accepted);
    REQUIRE(probe->input_method_events == 1);
    REQUIRE(probe->last_event.input_method.composition == "ź");
    REQUIRE(probe->last_event.input_method.selection_length == 1);
}

TEST_CASE("Scene stops accepted wheel events and rejects a second pointer",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto parent = view.content_item()->add<input_probe>();
    parent->width = 200;
    parent->height = 100;
    auto child = parent->add<input_probe>();
    child->width = 100;
    child->height = 100;
    child->accept_events = true;

    wheel_event wheel;
    wheel.position = {20, 20};
    wheel.angle_delta = {0, 1};
    view.send_wheel_event(wheel);
    REQUIRE(wheel.accepted);
    REQUIRE(child->wheel_events == 1);
    REQUIRE(parent->wheel_events == 0);

    pointer_event first;
    first.type = pointer_event_type::press;
    first.device = pointer_device_type::touch;
    first.id = 1;
    first.position = {20, 20};
    first.button = mouse_button::left;
    first.buttons = mouse_buttons::left;
    view.send_pointer_event(first);
    REQUIRE(first.accepted);

    pointer_event second = first;
    second.id = 2;
    second.accepted = false;
    view.send_pointer_event(second);
    REQUIRE_FALSE(second.accepted);
    REQUIRE(child->pointer_events == 1);

    first.type = pointer_event_type::release;
    first.buttons = mouse_buttons::none;
    first.accepted = false;
    view.send_pointer_event(first);
    REQUIRE(first.accepted);

    view.send_pointer_event(second);
    REQUIRE(second.accepted);
    REQUIRE(child->pointer_events == 3);
}

TEST_CASE("Releasing one of several mouse buttons keeps the grab",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 60};
    auto control = view.content_item()->add<button>();
    control->width = 100;
    control->height = 40;

    const auto send = [&](pointer_event_type type, float x,
                          mouse_button changed, mouse_buttons held) {
        pointer_event pointer;
        pointer.type = type;
        pointer.position = {x, 10};
        pointer.button = changed;
        pointer.buttons = held;
        view.send_pointer_event(pointer);
    };

    send(pointer_event_type::press, 10, mouse_button::left,
         mouse_buttons::left);
    send(pointer_event_type::press, 10, mouse_button::right,
         mouse_buttons::left | mouse_buttons::right);
    send(pointer_event_type::release, 10, mouse_button::right,
         mouse_buttons::left);
    REQUIRE(*control->pressed);
    send(pointer_event_type::move, 150, mouse_button::none,
         mouse_buttons::left);
    send(pointer_event_type::release, 150, mouse_button::left,
         mouse_buttons::none);
    REQUIRE_FALSE(*control->pressed);
}

TEST_CASE("A further button press keeps the original grabber", "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 40};
    auto first = view.content_item()->add<button>();
    first->width = 100;
    first->height = 40;
    auto second = view.content_item()->add<button>();
    second->x = 100;
    second->width = 100;
    second->height = 40;
    auto first_handler = make_ptr<tap_handler>(*first);
    auto second_handler = make_ptr<tap_handler>(*second);
    second_handler->accepted_buttons = mouse_buttons::right;
    int first_taps = 0;
    int second_taps = 0;
    first_handler->tapped.connect(
        [&](const auto&, mouse_button) { ++first_taps; });
    second_handler->tapped.connect(
        [&](const auto&, mouse_button) { ++second_taps; });

    const auto send = [&](pointer_event_type type, float x,
                          mouse_button changed, mouse_buttons held) {
        pointer_event pointer;
        pointer.type = type;
        pointer.position = {x, 10};
        pointer.button = changed;
        pointer.buttons = held;
        view.send_pointer_event(pointer);
    };

    send(pointer_event_type::press, 10, mouse_button::left,
         mouse_buttons::left);
    send(pointer_event_type::press, 150, mouse_button::right,
         mouse_buttons::left | mouse_buttons::right);
    REQUIRE(*first->pressed);
    REQUIRE_FALSE(*second->pressed);
    send(pointer_event_type::release, 150, mouse_button::right,
         mouse_buttons::left);
    send(pointer_event_type::release, 10, mouse_button::left,
         mouse_buttons::none);
    REQUIRE_FALSE(*first->pressed);
    REQUIRE_FALSE(*second->pressed);
    REQUIRE(second_taps == 0);
    REQUIRE(first_taps == 1);
}

TEST_CASE("Mouse area reports presses through pressed_changed",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->x = 10;
    area->y = 20;
    area->width = 50;
    area->height = 50;
    int clicks = 0;
    area->clicked.connect([&] { ++clicks; });
    mouse_event last;
    bool reject = false;
    area->pressed_changed += [&](mouse_event& mouse) {
        last = mouse;
        REQUIRE(*area->pressed);
        mouse.accepted = !reject;
    };

    const auto click = [&](key_modifiers modifiers) {
        pointer_event pointer;
        pointer.type = pointer_event_type::press;
        pointer.position = {25, 45};
        pointer.button = mouse_button::left;
        pointer.buttons = mouse_buttons::left;
        pointer.modifiers = modifiers;
        view.send_pointer_event(pointer);
        const bool accepted = pointer.accepted;
        const bool pressed = *area->pressed;
        pointer.type = pointer_event_type::release;
        pointer.buttons = mouse_buttons::none;
        view.send_pointer_event(pointer);
        return std::pair{accepted, pressed};
    };

    REQUIRE(click(key_modifiers::shift) == std::pair{true, true});
    REQUIRE(last.x == 15.0f);
    REQUIRE(last.y == 25.0f);
    REQUIRE(last.button == mouse_button::left);
    REQUIRE(last.buttons == mouse_buttons::left);
    REQUIRE(last.modifiers == key_modifiers::shift);
    REQUIRE_FALSE(last.was_held);
    REQUIRE(clicks == 1);

    reject = true;
    REQUIRE(click(key_modifiers::none) == std::pair{false, false});
    REQUIRE(clicks == 1);
}

TEST_CASE("Mouse area stays pressed until every button is released",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    auto area = view.content_item()->add<mouse_area>();
    area->width = 100;
    area->height = 100;
    int clicks = 0;
    area->clicked.connect([&] { ++clicks; });

    const auto send = [&](pointer_event_type type, mouse_button changed,
                          mouse_buttons held) {
        pointer_event pointer;
        pointer.type = type;
        pointer.position = {20, 20};
        pointer.button = changed;
        pointer.buttons = held;
        view.send_pointer_event(pointer);
    };

    send(pointer_event_type::press, mouse_button::left, mouse_buttons::left);
    send(pointer_event_type::press, mouse_button::right,
         mouse_buttons::left | mouse_buttons::right);
    send(pointer_event_type::release, mouse_button::right, mouse_buttons::left);
    REQUIRE(*area->pressed);
    REQUIRE(clicks == 0);
    send(pointer_event_type::release, mouse_button::left, mouse_buttons::none);
    REQUIRE_FALSE(*area->pressed);
    REQUIRE(clicks == 1);
}

TEST_CASE("Drag handler ignores releasing another held button",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{300, 100};
    auto area = view.content_item()->add<item>();
    area->width = 100;
    area->height = 100;
    auto drag = make_ptr<drag_handler>(*area);

    const auto send = [&](pointer_event_type type, float x,
                          mouse_button changed, mouse_buttons held) {
        pointer_event pointer;
        pointer.type = type;
        pointer.position = {x, 20};
        pointer.button = changed;
        pointer.buttons = held;
        view.send_pointer_event(pointer);
    };

    send(pointer_event_type::press, 20, mouse_button::left,
         mouse_buttons::left);
    send(pointer_event_type::move, 60, mouse_button::none, mouse_buttons::left);
    REQUIRE(*drag->active);
    send(pointer_event_type::move, 70, mouse_button::none, mouse_buttons::left);
    const auto dragged_x = drag->active_translation->x;
    REQUIRE(dragged_x > 0.0f);

    send(pointer_event_type::press, 60, mouse_button::right,
         mouse_buttons::left | mouse_buttons::right);
    send(pointer_event_type::release, 60, mouse_button::right,
         mouse_buttons::left);
    REQUIRE(*drag->active);

    send(pointer_event_type::move, 90, mouse_button::none, mouse_buttons::left);
    REQUIRE(drag->active_translation->x > dragged_x);
    send(pointer_event_type::release, 90, mouse_button::left,
         mouse_buttons::none);
    REQUIRE_FALSE(*drag->active);
}

TEST_CASE("A lost pointer sequence can be cancelled by the host",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    auto probe = view.content_item()->add<input_probe>();
    probe->width = 100;
    probe->height = 100;
    probe->accept_events = true;

    pointer_event touch;
    touch.type = pointer_event_type::press;
    touch.device = pointer_device_type::touch;
    touch.id = 1;
    touch.position = {20, 20};
    touch.button = mouse_button::left;
    touch.buttons = mouse_buttons::left;
    view.send_pointer_event(touch);
    REQUIRE(touch.accepted);

    auto next = touch;
    next.id = 2;
    next.accepted = false;
    view.send_pointer_event(next);
    REQUIRE_FALSE(next.accepted);

    view.cancel_pointer_sequence();
    view.send_pointer_event(next);
    REQUIRE(next.accepted);
}

TEST_CASE("Pointer handlers accept grabbed sequences", "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto area = view.content_item()->add<item>();
    area->width = 100;
    area->height = 100;
    auto handler = make_ptr<tap_handler>(*area);

    pointer_event pointer;
    pointer.type = pointer_event_type::press;
    pointer.position = {20, 20};
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    view.send_pointer_event(pointer);
    REQUIRE(pointer.accepted);

    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    pointer.accepted = false;
    view.send_pointer_event(pointer);
    REQUIRE(pointer.accepted);
}

TEST_CASE("Consumed pointer sequences stay accepted while dragging",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 60};
    auto first = view.content_item()->add<mouse_area>();
    first->width = 100;
    first->height = 20;
    auto second = view.content_item()->add<mouse_area>();
    second->x = 100;
    second->width = 100;
    second->height = 20;
    auto control = view.content_item()->add<button>();
    control->y = 20;
    control->width = 100;
    control->height = 40;

    const auto send = [&](pointer_event_type type, point position,
                          mouse_buttons buttons) {
        pointer_event pointer;
        pointer.type = type;
        pointer.position = position;
        pointer.button = mouse_button::left;
        pointer.buttons = buttons;
        view.send_pointer_event(pointer);
        return pointer.accepted;
    };

    REQUIRE_FALSE(
        send(pointer_event_type::move, {10, 10}, mouse_buttons::none));
    REQUIRE(send(pointer_event_type::press, {10, 10}, mouse_buttons::left));
    REQUIRE(send(pointer_event_type::move, {150, 10}, mouse_buttons::left));
    REQUIRE(send(pointer_event_type::release, {150, 10}, mouse_buttons::none));

    REQUIRE(send(pointer_event_type::press, {10, 30}, mouse_buttons::left));
    REQUIRE(send(pointer_event_type::move, {50, 30}, mouse_buttons::left));
    REQUIRE(send(pointer_event_type::release, {50, 30}, mouse_buttons::none));

    REQUIRE_FALSE(
        send(pointer_event_type::press, {150, 50}, mouse_buttons::left));
    REQUIRE_FALSE(
        send(pointer_event_type::move, {10, 10}, mouse_buttons::left));
}

TEST_CASE("Text input displays preedit and publishes the IME candidate area",
          "[input][ime]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    raster_target target{200, 100};
    auto editor = view.content_item()->add<text_input>();
    editor->x = 10;
    editor->y = 20;
    editor->width = 150;
    editor->height = 32;
    editor->text = "ab";
    editor->cursor_position = 1;
    editor->focus = true;
    REQUIRE(view.starts == 1);
    REQUIRE(view.area_updates == 0);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.input_area.x > 10.0f);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.area_updates == 1);

    input_method_event composition{"żą", 1, 1};
    view.send_input_method_event(composition);
    REQUIRE(editor->preedit_text == "żą");
    REQUIRE(editor->input_method_composing);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.input_area.x > 10.0f);
    REQUIRE(view.input_area.y >= 20.0f);
    REQUIRE(view.input_area.height > 0.0f);

    const auto previous_area = view.input_area;
    const auto previous_updates = view.area_updates;
    editor->x = 40;
    REQUIRE(view.snapshot());
    REQUIRE(view.area_updates == previous_updates);
    REQUIRE(view.input_area.x == previous_area.x);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.input_area.x > previous_area.x);

    text_input_event committed{"ż"};
    view.send_text_input_event(committed);
    REQUIRE(editor->text == "ażb");
    REQUIRE_FALSE(editor->input_method_composing);
    editor->focus = false;
    REQUIRE(view.stops == 1);
}

TEST_CASE("Pressing a focused editor starts text input again", "[input][ime]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    auto editor = view.content_item()->add<text_input>();
    editor->width = 150;
    editor->height = 32;

    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {20, 16};
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    pointer_event release = press;
    release.type = pointer_event_type::release;
    release.buttons = mouse_buttons::none;

    view.send_pointer_event(press);
    view.send_pointer_event(release);
    REQUIRE(editor->focus);
    REQUIRE(view.starts == 1);

    view.send_pointer_event(press);
    view.send_pointer_event(release);
    REQUIRE(view.starts == 2);

    editor->read_only = true;
    view.send_pointer_event(press);
    view.send_pointer_event(release);
    REQUIRE(view.starts == 2);
}

TEST_CASE("A touch focuses an editor and starts text input on release",
          "[input][ime]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    auto editor = view.content_item()->add<text_input>();
    editor->width = 150;
    editor->height = 32;

    pointer_event press;
    press.type = pointer_event_type::press;
    press.device = pointer_device_type::touch;
    press.id = 3;
    press.position = {20, 16};
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    pointer_event release = press;
    release.type = pointer_event_type::release;
    release.buttons = mouse_buttons::none;

    view.send_pointer_event(press);
    REQUIRE_FALSE(editor->focus);
    REQUIRE(view.starts == 0);
    view.send_pointer_event(release);
    REQUIRE(editor->focus);
    REQUIRE(view.starts == 1);

    view.send_pointer_event(press);
    REQUIRE(view.starts == 1);
    view.send_pointer_event(release);
    REQUIRE(view.starts == 2);
}

TEST_CASE("Text input sessions carry effective input method hints",
          "[input][ime]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    auto field = view.content_item()->add<text_input>();
    field->input_method_hints = input_method_hints::digits_only;
    field->focus = true;
    REQUIRE(view.starts == 1);
    REQUIRE(view.hints == input_method_hints::digits_only);

    field->echo_mode = text_input::password;
    REQUIRE(view.starts == 2);
    REQUIRE(view.hints ==
            (input_method_hints::digits_only | input_method_hints::hidden_text |
             input_method_hints::sensitive_data |
             input_method_hints::no_auto_uppercase |
             input_method_hints::no_predictive_text));

    field->echo_mode = text_input::password_echo_on_edit;
    field->input_method_hints = input_method_hints::hidden_text;
    REQUIRE(view.starts == 4);
    REQUIRE((view.hints & input_method_hints::hidden_text) ==
            input_method_hints::none);
    REQUIRE((view.hints & input_method_hints::sensitive_data) ==
            input_method_hints::sensitive_data);

    auto area = view.content_item()->add<text_edit>();
    area->focus = true;
    REQUIRE(view.starts == 5);
    REQUIRE(view.hints == input_method_hints::multi_line);

    field->input_method_hints = input_method_hints::none;
    REQUIRE(view.starts == 5);
}

TEST_CASE("An open context menu is destroyed with its text field",
          "[input][menu][ptr-lifetime]")
{
    runtime host_runtime;
    input_service_scene view{300, 200};
    auto field = make_ptr<text_field>();
    view.content_item()->add(field);
    field->width = 200;
    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {20, *field->height / 2};
    press.button = mouse_button::right;
    press.buttons = mouse_buttons::right;
    view.send_pointer_event(press);

    tracking_ptr<menu> context;
    for (const auto& child : view.overlay()->children())
    {
        if (auto* candidate =
                dynamic_cast<menu*>(detail::popup_in_overlay(child.get()));
            candidate && candidate->opened)
        {
            context = item::tracking_from(candidate);
            break;
        }
    }
    REQUIRE(context);
    field.reset();
    CHECK_FALSE(context);
}

TEST_CASE("Text field context menu copies, pastes and keeps the selection",
          "[input][menu]")
{
    runtime host_runtime;
    input_service_scene view{300, 200};
    auto field = view.content_item()->add<text_field>();
    field->width = 200;
    field->text = "hello world";
    field->focus = true;
    field->select(0, 5);

    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {field->position_to_rectangle(2).x, *field->height / 2};
    press.button = mouse_button::right;
    press.buttons = mouse_buttons::right;
    pointer_event release = press;
    release.type = pointer_event_type::release;
    release.buttons = mouse_buttons::none;
    view.send_pointer_event(press);
    view.send_pointer_event(release);

    menu* context = nullptr;
    for (auto& child : view.overlay()->children())
    {
        if (auto* candidate =
                dynamic_cast<menu*>(detail::popup_in_overlay(child.get())))
        {
            context = candidate;
        }
    }
    REQUIRE(context);
    REQUIRE(context->opened);
    REQUIRE(field->selected_text == "hello");
    REQUIRE(context->item_at(0)->enabled);
    REQUIRE_FALSE(context->item_at(2)->enabled);

    context->menu_item_at(1)->clicked();
    REQUIRE_FALSE(context->opened);
    REQUIRE(view.clipboard == "hello");
    REQUIRE(field->focus);
    REQUIRE(field->selected_text == "hello");

    field->cursor_position = *field->length;
    press.position = {field->position_to_rectangle(*field->length).x,
                      *field->height / 2};
    release.position = press.position;
    view.send_pointer_event(press);
    view.send_pointer_event(release);
    REQUIRE(context->opened);
    REQUIRE(context->item_at(2)->enabled);
    context->menu_item_at(2)->clicked();
    REQUIRE(field->text == "hello worldhello");
}

TEST_CASE("Text field context menu pastes an asynchronously read clipboard",
          "[input][menu]")
{
    runtime host_runtime;
    input_service_scene view{300, 200};
    view.install_services(true);
    auto field = view.content_item()->add<text_field>();
    field->width = 200;
    field->text = "abc";
    field->focus = true;
    int edits = 0;
    field->text_edited.connect([&] { ++edits; });

    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {field->position_to_rectangle(3).x + 20,
                      *field->height / 2};
    press.button = mouse_button::right;
    press.buttons = mouse_buttons::right;
    view.send_pointer_event(press);

    menu* context = nullptr;
    for (auto& child : view.overlay()->children())
    {
        if (auto* candidate =
                dynamic_cast<menu*>(detail::popup_in_overlay(child.get())))
        {
            context = candidate;
        }
    }
    REQUIRE(context);
    REQUIRE(context->item_at(2)->enabled);

    context->menu_item_at(2)->clicked();
    REQUIRE(view.pending_clipboard_read);
    REQUIRE(field->text == "abc");

    view.pending_clipboard_read("XYZ");
    REQUIRE(field->text == "abcXYZ");
    REQUIRE(edits == 1);
}

TEST_CASE("Pasting starts a password-echo-on-edit session like typing",
          "[input][menu]")
{
    runtime host_runtime;
    input_service_scene view{300, 200};
    view.clipboard = "new";
    auto field = view.content_item()->add<text_field>();
    field->width = 200;
    field->echo_mode = text_input::password_echo_on_edit;
    field->text = "secret";
    field->focus = true;
    int edits = 0;
    field->text_edited.connect([&] { ++edits; });

    key_event paste_key;
    paste_key.key = key_code::v;
    paste_key.modifiers = key_modifiers::left_control;
    paste_key.type = key_event_type::press;
    view.send_key_event(paste_key);
    REQUIRE(field->text == "new");
    REQUIRE(edits == 1);

    field->focus = false;
    field->text = "secret";
    field->focus = true;
    view.install_services(true);
    pointer_event press;
    press.type = pointer_event_type::press;
    press.position = {20, *field->height / 2};
    press.button = mouse_button::right;
    press.buttons = mouse_buttons::right;
    view.send_pointer_event(press);
    menu* context = nullptr;
    for (auto& child : view.overlay()->children())
    {
        if (auto* candidate =
                dynamic_cast<menu*>(detail::popup_in_overlay(child.get())))
        {
            context = candidate;
        }
    }
    REQUIRE(context);
    context->menu_item_at(2)->clicked();
    REQUIRE(view.pending_clipboard_read);
    view.pending_clipboard_read("menu");
    REQUIRE(field->text == "menu");
    REQUIRE(edits == 2);
}

TEST_CASE("Holding a finger on a text field opens its context menu",
          "[input][menu]")
{
    using namespace std::chrono_literals;
    runtime host_runtime;
    input_service_scene view{300, 200};
    auto field = view.content_item()->add<text_field>();
    field->width = 200;
    field->text = "hello world";

    pointer_event press;
    press.type = pointer_event_type::press;
    press.device = pointer_device_type::touch;
    press.id = 1;
    press.position = {field->position_to_rectangle(8).x, *field->height / 2};
    press.button = mouse_button::left;
    press.buttons = mouse_buttons::left;
    pointer_event move = press;
    move.type = pointer_event_type::move;
    pointer_event release = press;
    release.type = pointer_event_type::release;
    release.buttons = mouse_buttons::none;

    auto context_menu = [&]() -> menu* {
        for (auto& child : view.overlay()->children())
        {
            if (auto* candidate =
                    dynamic_cast<menu*>(detail::popup_in_overlay(child.get())))
            {
                return candidate;
            }
        }
        return nullptr;
    };

    view.send_pointer_event(press);
    host_runtime.advance(300ms);
    view.send_pointer_event(release);
    host_runtime.advance(1s);
    REQUIRE_FALSE(context_menu());

    view.send_pointer_event(press);
    move.position.x += 30;
    view.send_pointer_event(move);
    host_runtime.advance(1s);
    release.position = move.position;
    view.send_pointer_event(release);
    REQUIRE_FALSE(context_menu());

    field->deselect();
    release.position = press.position;
    view.send_pointer_event(press);
    host_runtime.advance(900ms);
    REQUIRE(context_menu());
    REQUIRE(context_menu()->opened);
    REQUIRE(field->selected_text == "world");
    view.send_pointer_event(release);
    REQUIRE(field->selected_text == "world");
    REQUIRE(context_menu()->opened);
    REQUIRE_FALSE(field->focus);
}

TEST_CASE("A new text-input session republishes an unchanged IME area",
          "[input][ime]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    raster_target target{200, 100};
    auto first = view.content_item()->add<text_input>();
    auto second = view.content_item()->add<text_input>();
    for (auto* editor : {first.get(), second.get()})
    {
        editor->width = 150;
        editor->height = 32;
    }

    first->focus = true;
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.area_updates == 1);

    second->focus = true;
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.area_updates == 2);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.area_updates == 2);
}

TEST_CASE("Text input uses scene clipboard services", "[input][clipboard]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    auto editor = view.content_item()->add<text_input>();
    editor->width = 150;
    editor->height = 32;
    editor->text = "copy me";
    editor->focus = true;
    editor->select_all();

    key_event copy;
    copy.type = key_event_type::press;
    copy.key = key_code::c;
    copy.modifiers = key_modifiers::control;
    view.send_key_event(copy);
    REQUIRE(copy.accepted);
    REQUIRE(view.clipboard == "copy me");

    editor->text = "";
    key_event paste;
    paste.type = key_event_type::press;
    paste.key = key_code::v;
    paste.modifiers = key_modifiers::control;
    view.send_key_event(paste);
    REQUIRE(paste.accepted);
    REQUIRE(editor->text == "copy me");
}

TEST_CASE("SDL adapter copies and normalizes input payloads", "[input][sdl]")
{
    SDL_Event source{};
    source.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    source.button.windowID = 42;
    source.button.which = 7;
    source.button.button = SDL_BUTTON_LEFT;
    source.button.x = 12.5f;
    source.button.y = 18.0f;
    source.button.clicks = 2;
    source.button.timestamp = 99;

    auto translated = to_circle_event(source);
    REQUIRE(translated.type == event_type::pointer);
    REQUIRE(translated.pointer.type == pointer_event_type::press);
    REQUIRE(translated.pointer.id == 7);
    REQUIRE(translated.pointer.position == (point{12.5f, 18.0f}));
    REQUIRE(translated.pointer.button == mouse_button::left);
    REQUIRE(translated.pointer.buttons == mouse_buttons::left);
    REQUIRE(translated.pointer.click_count == 2);
    REQUIRE(translated.pointer.timestamp == 99);
    REQUIRE(sdl_input_window_id(source) == 42);

    source.motion.which = SDL_TOUCH_MOUSEID;
    source.type = SDL_EVENT_MOUSE_MOTION;
    REQUIRE(to_circle_event(source).type == event_type::none);
    source.button.which = SDL_PEN_MOUSEID;
    source.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    REQUIRE(to_circle_event(source).type == event_type::none);

    char committed[] = "abc";
    source = {};
    source.type = SDL_EVENT_TEXT_INPUT;
    source.text.text = committed;
    translated = to_circle_event(source);
    committed[0] = 'x';
    REQUIRE(translated.type == event_type::text_input);
    REQUIRE(translated.text_input.text == "abc");

    source = {};
    source.type = SDL_EVENT_FINGER_DOWN;
    source.tfinger.fingerID = 11;
    source.tfinger.x = 0.25f;
    source.tfinger.y = 0.5f;
    source.tfinger.pressure = 0.4f;
    translated = to_circle_event(source, {200, 80});
    REQUIRE(translated.pointer.device == pointer_device_type::touch);
    REQUIRE(translated.pointer.position == (point{50, 40}));
    REQUIRE(translated.pointer.pressure == Approx(0.4f));

    source = {};
    source.type = SDL_EVENT_MOUSE_WHEEL;
    source.wheel.x = 2.0f;
    source.wheel.y = -3.0f;
    source.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    translated = to_circle_event(source);
    REQUIRE(translated.type == event_type::wheel);
    REQUIRE(translated.wheel.angle_delta == (point{2, 3}));

    source = {};
    source.type = SDL_EVENT_PEN_AXIS;
    source.paxis.which = 19;
    source.paxis.axis = SDL_PEN_AXIS_PRESSURE;
    source.paxis.value = 0.6f;
    source.paxis.x = 7.0f;
    source.paxis.y = 9.0f;
    translated = to_circle_event(source);
    REQUIRE(translated.type == event_type::pointer);
    REQUIRE(translated.pointer.device == pointer_device_type::pen);
    REQUIRE(translated.pointer.id == 19);
    REQUIRE(translated.pointer.position == (point{7, 9}));
    REQUIRE(translated.pointer.pressure == Approx(0.6f));

    runtime host_runtime;
    scene view{100, 100};
    auto probe = view.content_item()->add<input_probe>();
    probe->width = 100;
    probe->height = 100;
    source = {};
    source.type = SDL_EVENT_MOUSE_MOTION;
    source.motion.x = 20;
    source.motion.y = 20;
    probe->accept_events = true;
    REQUIRE(send_sdl_input_event(view, source));
    probe->accept_events = false;
    REQUIRE_FALSE(send_sdl_input_event(view, source));
}

TEST_CASE("Neutral key names do not require an SDL host", "[input][key]")
{
    REQUIRE(key_name(key_code::a) == "A");
    REQUIRE(key_name(key_code::tab) == "Tab");
    REQUIRE(key_name(key_code::f12) == "F12");
    REQUIRE(key_name(key_code::unknown).empty());
}

TEST_CASE("Simultaneous touch points route to independent grabbers",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{300, 100};
    auto left = view.content_item()->add<button>();
    left->width = 100;
    left->height = 100;
    auto right = view.content_item()->add<button>();
    right->x = 150;
    right->width = 100;
    right->height = 100;
    auto tapped = view.content_item()->add<item>();
    tapped->x = 260;
    tapped->width = 40;
    tapped->height = 100;
    auto tap = tapped->add<tap_handler>();
    int left_clicks = 0;
    int right_clicks = 0;
    int taps = 0;
    left->clicked += [&] { ++left_clicks; };
    right->clicked += [&] { ++right_clicks; };
    tap->tapped += [&](const handler_point&, mouse_button) { ++taps; };

    const auto touch = [&](pointer_event_type type, std::uint64_t id,
                           point position) {
        pointer_event ev;
        ev.type = type;
        ev.device = pointer_device_type::touch;
        ev.id = id;
        ev.position = position;
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                         : mouse_buttons::left;
        view.send_pointer_event(ev);
        return ev.accepted;
    };

    REQUIRE(touch(pointer_event_type::press, 1, {50, 50}));
    REQUIRE(touch(pointer_event_type::press, 2, {200, 50}));
    REQUIRE(touch(pointer_event_type::press, 3, {280, 50}));
    REQUIRE(*left->pressed);
    REQUIRE(*right->pressed);
    REQUIRE(touch(pointer_event_type::release, 2, {200, 50}));
    REQUIRE(right_clicks == 1);
    REQUIRE(*left->pressed);
    REQUIRE(touch(pointer_event_type::release, 3, {280, 50}));
    REQUIRE(taps == 1);
    REQUIRE(touch(pointer_event_type::release, 1, {50, 50}));
    REQUIRE(left_clicks == 1);

    touch(pointer_event_type::press, 4, {50, 50});
    touch(pointer_event_type::press, 5, {200, 50});
    view.cancel_pointer_sequence();
    REQUIRE_FALSE(*left->pressed);
    REQUIRE_FALSE(*right->pressed);
    REQUIRE_FALSE(touch(pointer_event_type::release, 4, {50, 50}));
    REQUIRE(left_clicks == 1);
}

TEST_CASE("Pointer handler points report velocity from timestamps",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{300, 100};
    auto surface = view.content_item()->add<item>();
    surface->width = 300;
    surface->height = 100;
    auto drag = surface->add<drag_handler>();
    drag->target = item_ptr{};
    const auto send = [&](pointer_event_type type, float x,
                          std::uint64_t milliseconds) {
        pointer_event ev;
        ev.type = type;
        ev.position = {x, 50};
        ev.button = mouse_button::left;
        ev.buttons = type == pointer_event_type::release ? mouse_buttons::none
                                                         : mouse_buttons::left;
        ev.timestamp = milliseconds * 1'000'000;
        view.send_pointer_event(ev);
    };
    send(pointer_event_type::press, 10, 100);
    send(pointer_event_type::move, 30, 110);
    send(pointer_event_type::move, 50, 120);
    REQUIRE(drag->centroid->velocity.x == Approx(2000));
    REQUIRE(drag->centroid->velocity.y == Approx(0));
    send(pointer_event_type::release, 50, 120);
}

TEST_CASE("A disabled ancestor stops a mouse area from receiving clicks",
          "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto panel = view.content_item()->add<item>();
    panel->width = 200;
    panel->height = 100;
    auto area = panel->add<mouse_area>();
    area->width = 200;
    area->height = 100;
    int clicks = 0;
    area->clicked += [&](mouse_event&) { ++clicks; };

    const auto click = [&] {
        for (auto type :
             {pointer_event_type::press, pointer_event_type::release})
        {
            pointer_event ev;
            ev.type = type;
            ev.position = {50, 50};
            ev.button = mouse_button::left;
            ev.buttons = type == pointer_event_type::press
                             ? mouse_buttons::left
                             : mouse_buttons::none;
            view.send_pointer_event(ev);
        }
    };
    panel->enabled = false;
    click();
    REQUIRE(clicks == 0);
    panel->enabled = true;
    click();
    REQUIRE(clicks == 1);
}

TEST_CASE("Mouse area accepts only its accepted buttons", "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto left_only = view.content_item()->add<mouse_area>();
    left_only->width = 100;
    left_only->height = 100;
    auto both = view.content_item()->add<mouse_area>();
    both->x = 100;
    both->width = 100;
    both->height = 100;
    both->accepted_buttons = mouse_buttons::left | mouse_buttons::right;
    int left_only_clicks = 0;
    int both_clicks = 0;
    left_only->clicked += [&](mouse_event&) { ++left_only_clicks; };
    both->clicked += [&](mouse_event&) { ++both_clicks; };

    const auto click = [&](float x, mouse_button button, mouse_buttons held) {
        pointer_event press;
        press.type = pointer_event_type::press;
        press.position = {x, 50};
        press.button = button;
        press.buttons = held;
        view.send_pointer_event(press);
        pointer_event release = press;
        release.type = pointer_event_type::release;
        release.buttons = mouse_buttons::none;
        release.accepted = false;
        view.send_pointer_event(release);
    };
    click(50, mouse_button::right, mouse_buttons::right);
    REQUIRE(left_only_clicks == 0);
    REQUIRE_FALSE(*left_only->pressed);
    click(150, mouse_button::right, mouse_buttons::right);
    REQUIRE(both_clicks == 1);
    click(50, mouse_button::left, mouse_buttons::left);
    REQUIRE(left_only_clicks == 1);
}

TEST_CASE("An unaccepted press reaches the item below", "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto below = view.content_item()->add<mouse_area>();
    below->width = 200;
    below->height = 100;
    auto above = view.content_item()->add<mouse_area>();
    above->width = 200;
    above->height = 100;
    above->accepted_buttons = mouse_buttons::right;
    int below_clicks = 0;
    int above_clicks = 0;
    below->clicked += [&](mouse_event&) { ++below_clicks; };
    above->clicked += [&](mouse_event&) { ++above_clicks; };

    const auto click = [&](mouse_button button, mouse_buttons held) {
        pointer_event press;
        press.type = pointer_event_type::press;
        press.position = {50, 50};
        press.button = button;
        press.buttons = held;
        view.send_pointer_event(press);
        pointer_event release = press;
        release.type = pointer_event_type::release;
        release.buttons = mouse_buttons::none;
        release.accepted = false;
        view.send_pointer_event(release);
    };
    click(mouse_button::left, mouse_buttons::left);
    REQUIRE(below_clicks == 1);
    REQUIRE(above_clicks == 0);
    click(mouse_button::right, mouse_buttons::right);
    REQUIRE(above_clicks == 1);
    REQUIRE(below_clicks == 1);
}

TEST_CASE("SDL wheel directions move Flickable towards the requested edge",
          "[input][sdl]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto content = view.content_item()->add<flickable>();
    content->width = 200;
    content->height = 100;
    content->content_width = 800;
    content->content_height = 600;

    SDL_Event source{};
    source.type = SDL_EVENT_MOUSE_WHEEL;
    source.wheel.mouse_x = 50;
    source.wheel.mouse_y = 50;
    source.wheel.x = 2;
    source.wheel.y = -3;
    SECTION("Normal SDL direction")
    {
        source.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    }
    SECTION("Flipped SDL direction")
    {
        source.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
        source.wheel.x *= -1;
        source.wheel.y *= -1;
    }
    REQUIRE(send_sdl_input_event(view, source));
    REQUIRE(content->content_x == Approx(80));
    REQUIRE(content->content_y == Approx(120));
    source.wheel.x *= -1;
    source.wheel.y *= -1;
    REQUIRE(send_sdl_input_event(view, source));
    REQUIRE(content->content_x == Approx(0));
    REQUIRE(content->content_y == Approx(0));
}

TEST_CASE("Keypad keys arrive as what they stand for", "[input]")
{
    const auto translated = [](SDL_Keycode key, SDL_Keymod modifiers) {
        SDL_Event source{};
        source.type = SDL_EVENT_KEY_DOWN;
        source.key.key = key;
        source.key.mod = modifiers;
        return to_circle_event(source).key;
    };
    REQUIRE(translated(SDLK_KP_7, SDL_KMOD_NUM).key == key_code::digit_7);
    REQUIRE(translated(SDLK_KP_7, SDL_KMOD_NUM).text == "7");
    REQUIRE(translated(SDLK_KP_7, SDL_KMOD_NONE).key == key_code::home);
    REQUIRE(translated(SDLK_KP_7, SDL_KMOD_NONE).text.empty());
    REQUIRE(translated(SDLK_KP_PLUS, SDL_KMOD_NONE).key == key_code::plus);
    REQUIRE(translated(SDLK_KP_PLUS, SDL_KMOD_NONE).text == "+");
    REQUIRE(translated(SDLK_KP_ENTER, SDL_KMOD_NUM).key ==
            key_code::keypad_enter);
    REQUIRE(translated(SDLK_INSERT, SDL_KMOD_NONE).key == key_code::insert);
}

TEST_CASE("Key events carry the typed character", "[input]")
{
    const auto text_of = [](SDL_Scancode scancode, SDL_Keymod modifiers) {
        SDL_Event source{};
        source.type = SDL_EVENT_KEY_DOWN;
        source.key.scancode = scancode;
        source.key.key = SDL_GetKeyFromScancode(scancode, SDL_KMOD_NONE, false);
        source.key.mod = modifiers;
        return to_circle_event(source).key.text;
    };
    // SDL starts with the US layout.
    REQUIRE(text_of(SDL_SCANCODE_A, SDL_KMOD_NONE) == "a");
    REQUIRE(text_of(SDL_SCANCODE_A, SDL_KMOD_LSHIFT) == "A");
    REQUIRE(text_of(SDL_SCANCODE_SLASH, SDL_KMOD_LSHIFT) == "?");
    REQUIRE(text_of(SDL_SCANCODE_LEFT, SDL_KMOD_NONE).empty());
    REQUIRE(text_of(SDL_SCANCODE_RETURN, SDL_KMOD_NONE).empty());
    REQUIRE(text_of(SDL_SCANCODE_DELETE, SDL_KMOD_NONE).empty());
}

TEST_CASE("Shortcuts match characters typed with Shift", "[input][scene]")
{
    runtime host_runtime;
    scene view{100, 100};
    std::string order;
    const auto add = [&](const char* sequence, char mark) {
        auto created = view.content_item()->add<shortcut>();
        created->sequence = sequence;
        created->activated += [&order, mark] { order += mark; };
        return created;
    };
    REQUIRE(*add("Ctrl++", 'p')->portable_text == "Ctrl++");
    REQUIRE(*add("Ctrl+=", 'e')->portable_text == "Ctrl+=");
    REQUIRE(*add("Ctrl+Shift+S", 'S')->portable_text == "Ctrl+Shift+S");
    REQUIRE(*add("Ctrl+S", 's')->portable_text == "Ctrl+S");
    REQUIRE(*add("Shift+Insert", 'i')->portable_text == "Shift+Ins");
    REQUIRE(*add("volume up", 'v')->portable_text == "Volume Up");
    const auto press = [&](key_code key, key_modifiers modifiers,
                           const char* text) {
        key_event event{key};
        event.modifiers = modifiers;
        event.text = text;
        view.send_key_event(event);
    };
    const auto control = key_modifiers::left_control;
    const auto control_shift = control | key_modifiers::left_shift;
    press(key_code::equal, control, "=");
    press(key_code::equal, control_shift, "+");
    press(key_code::s, control_shift, "S");
    press(key_code::s, control, "s");
    press(key_code::insert, key_modifiers::left_shift, "");
    press(key_code::volume_up, key_modifiers::none, "");
    REQUIRE(order == "epSsiv");
}
