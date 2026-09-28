#include <circle/scene.hpp>
#include <circle/runtime.hpp>
#include <circle/sdl_input_adapter.hpp>
#include <circle/render_target.hpp>
#include <circle/text_edit.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pen.h>

using namespace circle;

namespace {

class input_probe : public item
{
public:
    int pointer_events{};
    int wheel_events{};
    int text_events{};
    int input_method_events{};
    event last_event;

    bool is_mouse_target() const override { return true; }

protected:
    void on_event(const event& value) override
    {
        last_event = value;
        switch (value.type)
        {
        case event_type::pointer:
            ++pointer_events;
            break;
        case event_type::wheel:
            ++wheel_events;
            break;
        case event_type::text_input:
            ++text_events;
            break;
        case event_type::input_method:
            ++input_method_events;
            break;
        default:
            break;
        }
    }
};
class input_service_scene : public scene
{
public:
    using scene::scene;

    int starts{};
    int stops{};
    rect input_area;

    void start_text_input() override { ++starts; }
    void stop_text_input() override { ++stops; }
    void set_text_input_area(rect area) override { input_area = area; }
};


} // namespace

TEST_CASE("Scene accepts platform-neutral input", "[input][scene]")
{
    runtime host_runtime;
    scene view{200, 100};
    auto probe = view.content_item->add<input_probe>();
    probe->width = 200;
    probe->height = 100;
    probe->focus = true;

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
    REQUIRE(probe->wheel_events == 1);
    REQUIRE(probe->last_event.wheel.pixel_delta == (point{4, -8}));

    text_input_event text{"Zażółć"};
    view.send_text_input_event(text);
    REQUIRE(probe->text_events == 1);
    REQUIRE(probe->last_event.text_input.text == "Zażółć");

    input_method_event composition{"ź", 0, 1};
    view.send_input_method_event(composition);
    REQUIRE(probe->input_method_events == 1);
    REQUIRE(probe->last_event.input_method.composition == "ź");
    REQUIRE(probe->last_event.input_method.selection_length == 1);
}

TEST_CASE("Text edit displays preedit and publishes the IME candidate area",
          "[input][ime]")
{
    runtime host_runtime;
    input_service_scene view{200, 100};
    raster_target target{200, 100};
    auto editor = view.content_item->add<text_edit>();
    editor->x = 10;
    editor->y = 20;
    editor->width = 150;
    editor->height = 32;
    editor->value = "ab";
    editor->cursor_position = 1;
    editor->focus = true;
    REQUIRE(view.starts == 1);

    input_method_event composition{"żą", 1, 1};
    view.send_input_method_event(composition);
    REQUIRE(editor->preedit_text() == "żą");
    REQUIRE(editor->input_method_composing());
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(view.input_area.x > 10.0f);
    REQUIRE(view.input_area.y >= 20.0f);
    REQUIRE(view.input_area.height > 0.0f);

    text_input_event committed{"ż"};
    view.send_text_input_event(committed);
    REQUIRE(editor->value == "ażb");
    REQUIRE_FALSE(editor->input_method_composing());
    editor->focus = false;
    REQUIRE(view.stops == 1);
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
    source.button.timestamp = 99;

    auto translated = to_circle_event(source);
    REQUIRE(translated.type == event_type::pointer);
    REQUIRE(translated.pointer.type == pointer_event_type::press);
    REQUIRE(translated.pointer.id == 7);
    REQUIRE(translated.pointer.position == (point{12.5f, 18.0f}));
    REQUIRE(translated.pointer.button == mouse_button::left);
    REQUIRE(translated.pointer.buttons == mouse_buttons::left);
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
    REQUIRE(translated.wheel.angle_delta == (point{-2, 3}));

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
}
