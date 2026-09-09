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
    animation_driver& animation_driver();

protected:
    void handle_event(const event& ev);

private:
    font_database fonts_;
    std::vector<window*> windows_;
    std::vector<object_tracking> event_handlers_;
    bool quit_{false};
    int continuous_render_{0};
    std::unique_ptr<class animation_driver> animation_driver_;

private:
    friend class window;
};

inline application* app{};
// FIXME: globals such as `app` prevent using this library as a static library
// in executable-with-plugins scenarios. This should be fixed or documented.

} // namespace circle