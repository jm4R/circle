#include <circle/application.hpp>
#include <circle/item.hpp>
#include <circle/mouse_area.hpp>
#include <circle/pointer_handler.hpp>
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

class probe_handler : public circle::pointer_handler
{
public:
    enum class behavior
    {
        passive,
        exclusive_on_motion
    };

    probe_handler(circle::item& parent_item, behavior value)
        : pointer_handler{parent_item}, behavior_{value}
    {
    }

    int presses{};
    int motions{};
    int releases{};
    int cancellations{};

protected:
    event_result handle_pointer_event(
        const circle::event& ev, const circle::handler_point&) override
    {
        if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        {
            ++presses;
            return event_result::grab_passive;
        }
        if (ev.sdl->type == SDL_EVENT_MOUSE_MOTION)
        {
            ++motions;
            return behavior_ == behavior::exclusive_on_motion
                       ? event_result::grab_exclusive
                       : event_result::grab_passive;
        }
        if (ev.sdl->type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            ++releases;
            return event_result::release;
        }
        return event_result::ignore;
    }

    void handle_grab_canceled(const circle::handler_point&) override
    {
        ++cancellations;
    }

private:
    behavior behavior_;
};

} // namespace

int main()
{
    using namespace circle;

    application application;
    window window{320, 200};
    const auto window_id = only_window_id();

    auto click_target = make_ptr<mouse_area>();
    click_target->width = 120;
    click_target->height = 100;
    window.content_item->add(item::tracking_from(click_target.get()));
    int clicks{};
    click_target->clicked.connect([&] { ++clicks; });

    auto lower = make_ptr<item>();
    lower->width = 120;
    lower->height = 100;
    window.content_item->add(item::tracking_from(lower.get()));
    auto passive = make_ptr<probe_handler>(
        *lower, probe_handler::behavior::passive);

    auto upper = make_ptr<item>();
    upper->width = 120;
    upper->height = 100;
    window.content_item->add(item::tracking_from(upper.get()));
    auto drag = make_ptr<probe_handler>(
        *upper, probe_handler::behavior::exclusive_on_motion);

    post_motion(window_id, 20, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 20, 20);

    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_DOWN, 30, 30);
    post_motion(window_id, 55, 30);
    post_button(window_id, SDL_EVENT_MOUSE_BUTTON_UP, 55, 30);

    application.quit();
    application.exec();

    require(clicks == 2,
            "Independent handlers blocked the existing item target");
    require(passive->presses == 2 && drag->presses == 2,
            "Overlapping passive handlers did not both receive presses");
    require(drag->motions == 1 && passive->motions == 1,
            "Exclusive grab incorrectly blocked a passive observer");
    require(passive->cancellations == 0,
            "Exclusive grab incorrectly canceled a passive observer");
    require(drag->releases == 2 && passive->releases == 2,
            "Grabbed handlers did not receive the expected releases");
    require(!*drag->active && !*passive->active,
            "Handler remained active after release");

    std::puts("Pointer handler routing checks passed");
}
