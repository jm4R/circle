#pragma once

#include <circle/easing.hpp>
#include <circle/fwd.hpp>
#include <circle/object.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

namespace circle {
namespace detail {
struct animation_driver_impl;
} // namespace detail

class number_animation : public object
{
public: /*properties*/
    property<unit>        from;                          // start value; unset = target's current value at start()
    property<unit>        to;                            // end value
    property<int>         duration{250};                 // milliseconds
    property<easing_curve> easing{circle::easing::linear};
    property<int>         loops{1};                      // -1 = infinite
    property<bool>        running;                       // read-only: true while animating

public: /*signals*/
    signal<> finished;

public:
    explicit number_animation() = default;
    explicit number_animation(property<unit>& target);

    void set_target(property<unit>& target);

    void start();
    void stop();

private:
    friend struct detail::animation_driver_impl;
    void advance(int delta_ms);

    property<unit>* target_{};
    bool            from_set_{};
    unit            from_value_{};
    unit            to_value_{};
    int             elapsed_{};
    int             current_loop_{};
};

} // namespace circle
