#include <circle/application.hpp>

#include <circle/animation_driver.hpp>
#include <circle/window.hpp>
#include <circle/shortcut.hpp>

#include "private/gfx.hpp"
#include "private/standard_fonts/standard_fonts.hpp"

#include <algorithm>
#include <cassert>

namespace circle {

namespace {
bool& application_alive_guard()
{
    static bool guard{};
    return guard;
}
} // namespace

application_base::application_base()
{
    auto& guard = application_alive_guard();
    assert(!guard);

    gfx::init_engine();
    if (!detail::register_circle_events())
    {
        gfx::destroy_engine();
        throw "Initialization error: unable to register events";
    }

    guard = true;
}

application_base::~application_base()
{
    gfx::destroy_engine();
    application_alive_guard() = false;
}

application::application()
{
    fonts_.add_memory(reinterpret_cast<std::byte*>(Roboto_Regular_ttf),
                      Roboto_Regular_ttf_len);
    app = this;
    animation_driver_ = make_timer_driver();
}

application::~application()
{
    animation_driver_.reset();
    shortcuts_.clear();
    event_handlers_.clear();
    app = nullptr;
}

int application::exec()
{
    while (!quit_)
    {
        if (continuous_render_ > 0)
        {
            gfx::event ev;
            while (gfx::event_poll(ev))
                handle_event(to_circle_event(ev));

            before_frame();

            for (auto* w : windows_)
                w->redraw();
        }
        else
        {
            gfx::event ev;
            gfx::event_wait(ev);
            handle_event(to_circle_event(ev));

            while (gfx::event_poll(ev))
                handle_event(to_circle_event(ev));

            for (auto* w : windows_)
                w->render_if_dirty();
        }
    }
    return 0;
}

void application::quit()
{
    gfx::event ev{};
    ev.type = SDL_EVENT_QUIT;
    gfx::event_push(ev);
}

void application::register_event_handler(object_tracking obj)
{
    event_handlers_.erase(
        std::remove_if(event_handlers_.begin(), event_handlers_.end(),
                       [](const auto& entry) { return !entry; }),
        event_handlers_.end());
    event_handlers_.push_back(std::move(obj));
}

void application::unregister_event_handler(object* obj)
{
    for (auto& entry : event_handlers_)
    {
        if (entry.get() == obj)
            entry = {};
    }
}

bool application::post_event(event ev)
{
    auto sdl_ev = to_sdl_event(ev);
    return SDL_PushEvent(&sdl_ev);
}

void application::register_shortcut(tracking_ptr<shortcut> value)
{
    shortcuts_.erase(
        std::remove_if(shortcuts_.begin(), shortcuts_.end(),
                       [](const auto& entry) { return !entry; }),
        shortcuts_.end());
    shortcuts_.push_back(std::move(value));
}

void application::unregister_shortcut(shortcut* value)
{
    for (auto& entry : shortcuts_)
    {
        if (entry.get() == value)
        {
            entry = {};
        }
    }
}

bool application::dispatch_shortcut(window& owner, key_event& event)
{
    std::vector<shortcut*> matches;
    for (auto& candidate : shortcuts_)
    {
        if (candidate && candidate->matches(owner, event))
        {
            matches.push_back(candidate.get());
        }
    }
    if (matches.empty())
    {
        return false;
    }

    event.accepted = true;
    if (matches.size() == 1)
    {
        matches.front()->activated();
    }
    else
    {
        for (auto* candidate : matches)
        {
            candidate->activated_ambiguously();
        }
    }
    return true;
}

void application::detach_shortcuts(window& owner)
{
    for (auto& candidate : shortcuts_)
    {
        if (candidate && candidate->owner_ == &owner)
        {
            candidate->owner_ = nullptr;
        }
    }
}

font_database& application::fonts()
{
    return fonts_;
}

void application::request_continuous_render()
{
    ++continuous_render_;
}

void application::release_continuous_render()
{
    if (continuous_render_ > 0)
        --continuous_render_;
}

void application::set_vsync(bool enabled)
{
    if (!windows_.empty())
        windows_.front()->set_vsync(enabled);
}

void application::install_animation_driver(std::unique_ptr<class animation_driver> driver)
{
    animation_driver_ = std::move(driver);
}

circle::animation_driver& application::animation_driver()
{
    return *animation_driver_;
}

void application::handle_event(const event& ev)
{
    if (ev.type == event_type::sdl && ev.sdl->type == SDL_EVENT_QUIT)
    {
        quit_ = true;
    }

    for (auto* w : windows_)
    {
        w->handle_event(ev);
    }

    for (auto& obj : event_handlers_)
    {
        if (obj)
        {
            obj->on_event(ev);
        }
    }
}

} // namespace circle
