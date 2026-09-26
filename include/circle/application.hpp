#pragma once

#include <circle/event.hpp>
#include <circle/fwd.hpp>
#include <circle/object.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/utils/font_database.hpp>
#include <circle/utils/gfx.hpp>

#include <memory>
#include <vector>

namespace circle {

class application_base
{
public:
    explicit application_base();
    ~application_base();
};

class application : private application_base
{
public:
    application();
    ~application();

    application& operator=(application&&) = delete;

    // On Emscripten, exec() hands the loop to the browser and never returns;
    // quit() then stops the loop and exits the wasm program.
    int exec();
    void quit();

    void register_event_handler(object_tracking obj);
    void unregister_event_handler(object* obj);
    bool post_event(event ev);

    font_database& fonts();

    signal<> before_frame;
    void request_continuous_render();
    void release_continuous_render();
    void set_vsync(bool enabled);
    void install_animation_driver(std::unique_ptr<animation_driver> driver);
    circle::animation_driver& animation_driver();

protected:
    void handle_event(const event& ev);

private:
    void process_frame(bool wait_for_event);
    void handle_sdl_event(const gfx::event& event);
    void register_shortcut(tracking_ptr<shortcut> value);
    void unregister_shortcut(shortcut* value);
    bool dispatch_shortcut(scene& owner, key_event& event);
    void detach_shortcuts(scene& owner);

private:
    font_database fonts_;
    std::vector<window*> windows_;
    std::vector<object_tracking> event_handlers_;
    std::vector<tracking_ptr<shortcut>> shortcuts_;
    bool quit_{false};
    int continuous_render_{0};
    std::unique_ptr<class animation_driver> animation_driver_;

private:
    friend class scene;
    friend class window;
    friend class shortcut;
};

inline application* app{};
// FIXME: globals such as `app` prevent using this library as a static library
// in executable-with-plugins scenarios. This should be fixed or documented.

} // namespace circle