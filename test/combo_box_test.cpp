#include <circle/controls/combo_box.hpp>
#include <circle/controls/popup.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>

using namespace circle;

namespace {

class driven_combo_box : public combo_box
{
public:
    void click(float x, float y)
    {
        SDL_Event source{};
        source.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        source.button.button = SDL_BUTTON_LEFT;
        source.button.x = x;
        source.button.y = y;
        event ev{event_type::sdl};
        ev.sdl = &source;
        on_event(ev);

        source.type = SDL_EVENT_MOUSE_BUTTON_UP;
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

TEST_CASE("combo box selects the first item and publishes current text")
{
    combo_box combo;
    REQUIRE(combo.current_index == -1);
    REQUIRE(combo.current_text->empty());

    combo.model = std::vector<std::string>{"One", "Two", "Three"};
    REQUIRE(combo.count() == 3);
    REQUIRE(combo.current_index == 0);
    REQUIRE(combo.current_text == "One");

    combo.current_index = 2;
    REQUIRE(combo.current_text == "Three");
}

TEST_CASE("combo box repairs its index when the model shrinks")
{
    combo_box combo;
    combo.model = std::vector<std::string>{"One", "Two", "Three"};
    combo.current_index = 2;
    combo.model = std::vector<std::string>{"Only"};

    REQUIRE(combo.current_index == 0);
    REQUIRE(combo.current_text == "Only");

    combo.model = std::vector<std::string>{};
    REQUIRE(combo.current_index == -1);
    REQUIRE(combo.current_text->empty());
    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE("combo box opens by mouse and exposes popup hit target")
{
    driven_combo_box combo;
    combo.width = 160;
    combo.height = 36;
    combo.model = std::vector<std::string>{"One", "Two"};

    combo.click(10, 10);
    REQUIRE(combo.popup_open);
    REQUIRE(combo.find_mouse_target(10, 44) != nullptr);
    REQUIRE(combo.find_mouse_target(10, 44) != &combo);

    combo.click(10, 10);
    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE("combo box tracks popup dismissal")
{
    driven_combo_box combo;
    combo.model = std::vector<std::string>{"One", "Two"};
    combo.click(10, 10);
    REQUIRE(combo.popup_open);

    auto* popup = dynamic_cast<circle::popup*>(combo.children().front().get());
    REQUIRE(popup);
    popup->close();

    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE("combo box keyboard navigation activates selections")
{
    driven_combo_box combo;
    combo.model = std::vector<std::string>{"One", "Two", "Three"};
    combo.focus = true;
    int activated = -1;
    combo.activated += [&](int index) { activated = index; };

    combo.key(key_code::down);
    REQUIRE(combo.current_index == 1);
    REQUIRE(activated == 1);

    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    combo.key(key_code::down);
    combo.key(key_code::return_key);
    REQUIRE(combo.current_index == 2);
    REQUIRE(combo.current_text == "Three");
    REQUIRE(activated == 2);
    REQUIRE_FALSE(combo.popup_open);
}

TEST_CASE("combo box escape dismisses its popup")
{
    driven_combo_box combo;
    combo.model = std::vector<std::string>{"One"};
    combo.focus = true;
    combo.key(key_code::space);
    REQUIRE(combo.popup_open);
    combo.key(key_code::escape);
    REQUIRE_FALSE(combo.popup_open);
}
