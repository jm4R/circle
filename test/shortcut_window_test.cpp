#include <catch2/catch.hpp>
#include <circle/application.hpp>
#include <circle/item.hpp>
#include <circle/shortcut.hpp>
#include <circle/window.hpp>

#include "private/gfx.hpp"

#include <SDL3/SDL_events.h>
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
    require(windows.size() == 1, "Could not identify the first SDL window");
    return windows.front();
}

SDL_WindowID other_window_id(SDL_WindowID known)
{
    const auto windows = circle::gfx::window_ids();
    require(windows.size() == 2, "Could not identify both SDL windows");
    SDL_WindowID result{};
    for (const auto candidate : windows)
    {
        if (candidate != known)
        {
            result = candidate;
        }
    }
    require(result != 0, "Could not identify the second SDL window");
    return result;
}

void post_key(SDL_WindowID window, SDL_Keycode key, SDL_Keymod modifiers,
              bool repeat = false)
{
    SDL_Event value{};
    value.type = SDL_EVENT_KEY_DOWN;
    value.key.windowID = window;
    value.key.key = key;
    value.key.mod = modifiers;
    value.key.repeat = repeat;
    require(circle::gfx::event_push(value),
            "Could not post a keyboard event");
}

} // namespace

TEST_CASE("Shortcut dispatch, scope and ambiguity checks")
{
    using namespace circle;

    application application;
    window first_window{320, 200};
    const auto first_id = only_window_id();
    window second_window{320, 200};
    const auto second_id = other_window_id(first_id);

    auto focused = make_ptr<item>();
    first_window.content_item()->add(focused);
    focused->focus = true;
    int focused_keys{};
    focused->key_pressed.connect([&] { ++focused_keys; });

    auto first_save = make_ptr<shortcut>(first_window);
    first_save->sequence = "Ctrl+S";
    int first_save_count{};
    first_save->activated.connect([&] { ++first_save_count; });

    auto second_save = make_ptr<shortcut>(second_window);
    second_save->sequences = std::vector<std::string>{"Ctrl+S"};
    int second_save_count{};
    second_save->activated.connect([&] { ++second_save_count; });

    auto global_quit = make_ptr<shortcut>(second_window);
    global_quit->sequence = "Ctrl+Q";
    global_quit->context = shortcut::shortcut_context::application_shortcut;
    int global_count{};
    global_quit->activated.connect([&] { ++global_count; });

    auto no_repeat = make_ptr<shortcut>(first_window);
    no_repeat->sequence = "Ctrl+R";
    no_repeat->auto_repeat = false;
    int repeat_count{};
    no_repeat->activated.connect([&] { ++repeat_count; });

    auto ambiguous_one = make_ptr<shortcut>(first_window);
    auto ambiguous_two = make_ptr<shortcut>(first_window);
    ambiguous_one->sequence = "Alt+A";
    ambiguous_two->sequence = "Alt+A";
    int ambiguous_count{};
    ambiguous_one->activated_ambiguously.connect(
        [&] { ++ambiguous_count; });
    ambiguous_two->activated_ambiguously.connect(
        [&] { ++ambiguous_count; });

    auto destructive_one = make_ptr<shortcut>(first_window);
    auto destructive_two = make_ptr<shortcut>(first_window);
    destructive_one->sequence = "Alt+D";
    destructive_two->sequence = "Alt+D";
    int destructive_count{};
    destructive_one->activated_ambiguously.connect(
        [&] { ++destructive_count; });
    destructive_two->activated_ambiguously.connect([&] {
        ++destructive_count;
        destructive_two = {};
    });

    require(*first_save->portable_text == "Ctrl+S" &&
                *first_save->native_text == "Ctrl+S",
            "Shortcut text properties did not follow sequence");

    post_key(first_id, SDLK_S, SDL_KMOD_LCTRL);
    post_key(second_id, SDLK_S, SDL_KMOD_RCTRL);
    post_key(first_id, SDLK_Q, SDL_KMOD_LCTRL);
    post_key(first_id, SDLK_R, SDL_KMOD_LCTRL, true);
    post_key(first_id, SDLK_A, SDL_KMOD_LALT);
    post_key(first_id, SDLK_D, SDL_KMOD_LALT);
    application.quit();
    application.exec();

    require(first_save_count == 1 && second_save_count == 1,
            "WindowShortcut crossed window boundaries");
    require(global_count == 1,
            "ApplicationShortcut did not cross window boundaries");
    require(repeat_count == 0, "auto_repeat=false accepted a repeated key");
    require(ambiguous_count == 1,
            "Ambiguous shortcuts did not report ambiguity to one candidate");
    require(destructive_count == 1 && !destructive_two,
            "Ambiguous shortcut could not destroy itself in its callback");
    require(focused_keys == 1,
            "Shortcut dispatch did not consume matched key presses");
}
