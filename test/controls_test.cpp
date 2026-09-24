#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/controls/switch_control.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>

#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

using namespace circle;

namespace {

SkColor center_pixel(button& value)
{
    auto surface =
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(100, 40));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    gfx::context context;
    context.canvas = surface->getCanvas();
    context.surface = surface.get();
    value.render(context);

    SkColor result{};
    REQUIRE(surface->readPixels(SkImageInfo::MakeN32Premul(1, 1),
                                &result, sizeof(result), 50, 18));
    return result;
}

template <typename T>
class driven : public T
{
public:
    void move(float x, float y)
    {
        SDL_Event source{};
        source.type = SDL_EVENT_MOUSE_MOTION;
        source.motion.x = x;
        source.motion.y = y;
        event ev{event_type::sdl};
        ev.sdl = &source;
        this->on_event(ev);
    }

    void press(float x, float y)
    {
        SDL_Event source{};
        source.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        source.button.button = SDL_BUTTON_LEFT;
        source.button.x = x;
        source.button.y = y;
        event ev{event_type::sdl};
        ev.sdl = &source;
        this->on_event(ev);
    }

    void release(float x, float y)
    {
        SDL_Event source{};
        source.type = SDL_EVENT_MOUSE_BUTTON_UP;
        source.button.button = SDL_BUTTON_LEFT;
        source.button.x = x;
        source.button.y = y;
        event ev{event_type::sdl};
        ev.sdl = &source;
        this->on_event(ev);
    }

    void key(key_code code)
    {
        key_event ev{code, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        this->key_pressed(ev);
    }
};

} // namespace

TEST_CASE("button activates on a completed click")
{
    auto control = make_ptr<driven<button>>();
    control->width = 100;
    control->height = 36;
    int clicks = 0;
    control->clicked += [&] { ++clicks; };

    control->press(10, 10);
    REQUIRE(control->pressed);
    REQUIRE(control->focus);
    control->release(10, 10);

    REQUIRE_FALSE(control->pressed);
    REQUIRE(clicks == 1);
}

TEST_CASE("button flat and highlighted states match the QML surface")
{
    button control;
    control.width = 100;
    control.height = 36;
    REQUIRE_FALSE(*control.flat);
    REQUIRE_FALSE(*control.highlighted);

    const auto initial_revision = control.visual_revision();
    control.flat = true;
    REQUIRE(control.visual_revision() > initial_revision);
    REQUIRE(center_pixel(control) == SK_ColorTRANSPARENT);

    control.highlighted = true;
    const auto accent = light_theme().accent;
    REQUIRE(center_pixel(control) ==
            SkColorSetARGB(accent.a, accent.r, accent.g, accent.b));
}

TEST_CASE("button cancels a click released outside")
{
    driven<button> control;
    control.width = 100;
    control.height = 36;
    int clicks = 0;
    control.clicked += [&] { ++clicks; };

    control.press(10, 10);
    control.move(120, 10);
    control.release(120, 10);

    REQUIRE_FALSE(control.hovered);
    REQUIRE(clicks == 0);
}

TEST_CASE("disabled button cannot activate")
{
    driven<button> control;
    control.width = 100;
    control.height = 36;
    control.enabled = false;
    int clicks = 0;
    control.clicked += [&] { ++clicks; };

    control.press(10, 10);
    control.release(10, 10);
    REQUIRE_FALSE(control.pressed);
    REQUIRE(clicks == 0);
}

TEST_CASE("button supports keyboard activation")
{
    driven<button> control;
    control.focus = true;
    int clicks = 0;
    control.clicked += [&] { ++clicks; };

    control.key(key_code::space);
    control.key(key_code::return_key);
    REQUIRE(clicks == 2);
}

TEST_CASE("check box and switch toggle on activation")
{
    driven<check_box> check;
    check.width = 120;
    check.height = 24;
    check.press(5, 5);
    check.release(5, 5);
    REQUIRE(check.checked);

    driven<switch_control> toggle;
    toggle.focus = true;
    toggle.key(key_code::space);
    REQUIRE(toggle.checked);
}

TEST_CASE("toggled reports interactive checked changes only")
{
    driven<check_box> check;
    check.width = 120;
    check.height = 24;
    int toggles = 0;
    check.toggled += [&] { ++toggles; };

    check.checked = true;
    check.checked = false;
    REQUIRE(toggles == 0);

    check.press(5, 5);
    check.release(5, 5);
    REQUIRE(check.checked);
    REQUIRE(toggles == 1);
}

TEST_CASE("radio buttons are exclusive among sibling group members")
{
    auto parent = make_ptr<item>();
    auto first = make_ptr<driven<radio_button>>();
    auto second = make_ptr<driven<radio_button>>();
    auto separate = make_ptr<driven<radio_button>>();
    separate->group = "other";
    parent->add(first);
    parent->add(second);
    parent->add(separate);

    first->checked = true;
    separate->checked = true;
    second->checked = true;

    REQUIRE_FALSE(first->checked);
    REQUIRE(second->checked);
    REQUIRE(separate->checked);
}

TEST_CASE("button family publishes useful implicit sizes")
{
    button push;
    check_box check;
    radio_button radio;
    switch_control toggle;

    push.text = "Continue";
    check.text = radio.text = toggle.text = "Option";

    REQUIRE(push.implicit_width >= 72);
    REQUIRE(push.implicit_height == light_theme().control_height);
    REQUIRE(check.implicit_width > light_theme().indicator_size);
    REQUIRE(radio.implicit_width > light_theme().indicator_size);
    REQUIRE(toggle.implicit_width > light_theme().indicator_size);
}
