#include <circle/controls/progress_bar.hpp>
#include <circle/controls/slider.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>

using namespace circle;

namespace {

class driven_slider : public slider
{
public:
    void press(float x, float y)
    {
        SDL_Event source{};
        source.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        source.button.button = SDL_BUTTON_LEFT;
        source.button.x = x;
        source.button.y = y;
        event ev{event_type::sdl};
        ev.sdl = &source;
        on_event(ev);
    }

    void move(float x, float y)
    {
        SDL_Event source{};
        source.type = SDL_EVENT_MOUSE_MOTION;
        source.motion.x = x;
        source.motion.y = y;
        event ev{event_type::sdl};
        ev.sdl = &source;
        on_event(ev);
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
        on_event(ev);
    }

    void key(key_code code)
    {
        key_event ev{code, SDL_SCANCODE_UNKNOWN, key_modifiers::none, false,
                     false};
        key_pressed(ev);
    }
};

} // namespace

TEST_CASE("progress bar clamps and normalizes its value")
{
    progress_bar bar;
    bar.from = 10;
    bar.to = 20;
    bar.value = 15;
    REQUIRE(*bar.position == Approx(0.5f));
    REQUIRE(*bar.visual_position == Approx(0.5f));
    REQUIRE_FALSE(*bar.indeterminate);

    bar.value = 30;
    REQUIRE(bar.value == 20.0f);
    REQUIRE(*bar.position == Approx(1.0f));
}

TEST_CASE("progress bar supports reversed and degenerate ranges")
{
    progress_bar bar;
    bar.from = 100;
    bar.to = 0;
    bar.value = 25;
    REQUIRE(*bar.position == Approx(0.75f));

    bar.to = 100;
    REQUIRE(*bar.position == Approx(0.0f));

    int position_changes = 0;
    bar.position.value_changed().connect(
        [&] { ++position_changes; });
    bar.from = 0;
    REQUIRE(*bar.position == Approx(1.0f));
    REQUIRE(position_changes == 1);

    bar.indeterminate = true;
    REQUIRE(*bar.indeterminate);
}

TEST_CASE("slider click and drag update a stepped value")
{
    driven_slider slider;
    slider.width = 118;
    slider.height = 18;
    slider.from = 0;
    slider.to = 100;
    slider.step_size = 10;
    int moves = 0;
    slider.moved += [&] { ++moves; };

    slider.press(59, 9);
    REQUIRE(slider.value == 50.0f);
    slider.move(109, 9);
    REQUIRE(slider.value == 100.0f);
    slider.release(109, 9);
    REQUIRE(moves == 2);
}

TEST_CASE("vertical slider increases toward the top")
{
    driven_slider slider;
    slider.orientation = slider::vertical;
    slider.width = 18;
    slider.height = 118;
    slider.from = 0;
    slider.to = 1;

    slider.press(9, 9);
    REQUIRE(slider.value == Approx(1.0f));
    slider.move(9, 109);
    REQUIRE(slider.value == Approx(0.0f));
}

TEST_CASE("slider keyboard interaction follows range direction")
{
    driven_slider slider;
    slider.from = 10;
    slider.to = 0;
    slider.value = 6;
    slider.step_size = 2;
    slider.focus = true;

    slider.key(key_code::right);
    REQUIRE(slider.value == 4.0f);
    slider.key(key_code::left);
    REQUIRE(slider.value == 6.0f);
    slider.key(key_code::end);
    REQUIRE(slider.value == 0.0f);
    slider.key(key_code::home);
    REQUIRE(slider.value == 10.0f);
}

TEST_CASE("slider orientation changes its implicit dimensions")
{
    slider control;
    REQUIRE(control.implicit_width == 160.0f);
    REQUIRE(control.implicit_height == light_theme().slider_thumb_size);

    control.orientation = slider::vertical;
    REQUIRE(control.implicit_width == light_theme().slider_thumb_size);
    REQUIRE(control.implicit_height == 160.0f);
}
