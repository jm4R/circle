#pragma once

#include <circle/event.hpp>
#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/utils/gfx.hpp>
#include <memory>
#include <vector>

namespace circle {

class window;
class behavior;
class number_animation;

class object : public circle::enable_tracking_from_this<object>
{
public:
    object();
    virtual ~object();

    behavior& behavior_on(property<unit>& target,
                          ptr<number_animation> animation);

    object(const object&) = delete;
    object& operator=(const object&) = delete;
    object(object&&) = delete;
    object& operator=(object&&) = delete;

    virtual bool drawable() const;

protected:
    void set_window(window* win);
    virtual void on_event(const event& ev);

protected:
    window* window_{};

private:
    std::vector<std::unique_ptr<behavior>> behaviors_;
    friend class application;
    friend class scene;
    friend class window;
};

using object_ptr = circle::ptr<object>;
using object_tracking = circle::tracking_ptr<object>;

} // namespace circle
