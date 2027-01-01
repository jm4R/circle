#pragma once

#include <circle/export.hpp>

#include <circle/event.hpp>
#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/utils/gfx.hpp>
#include <memory>
#include <vector>

namespace circle {

class behavior_base;
template <typename T>
class behavior;
class number_animation;
template <typename T>
class property_animation;

namespace detail {
template <typename T>
struct behavior_animation
{
    using type = property_animation<T>;
};
template <>
struct behavior_animation<unit>
{
    using type = number_animation;
};
} // namespace detail

class CIRCLE_API object : public circle::enable_tracking_from_this<object>
{
public:
    object();
    virtual ~object();

    // Defined in circle/behavior.hpp.
    template <typename T>
    behavior<T>& behavior_on(
        property<T>& target,
        ptr<typename detail::behavior_animation<T>::type> animation);

    object(const object&) = delete;
    object& operator=(const object&) = delete;
    object(object&&) = delete;
    object& operator=(object&&) = delete;

    virtual bool drawable() const;

protected:
    virtual void on_event(event& ev);

private:
    friend class item;
    friend class popup;
    using enable_tracking_from_this<object>::invalidate_tracking;

    std::vector<std::unique_ptr<behavior_base>> behaviors_;
    friend class application;
    friend class scene;
};

using object_ptr = circle::ptr<object>;
using object_tracking = circle::tracking_ptr<object>;

} // namespace circle
