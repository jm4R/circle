#pragma once

#include <circle/event.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/utils/gfx.hpp>

namespace circle {

class window;

class object : public circle::enable_tracking_from_this<object>
{
public:
    explicit object() = default;
    virtual ~object() = default;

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
    friend class application;
    friend class window;
};

using object_ptr = circle::ptr<object>;
using object_tracking = circle::tracking_ptr<object>;

} // namespace circle