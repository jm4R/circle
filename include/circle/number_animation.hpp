#pragma once

#include <circle/easing.hpp>
#include <circle/fwd.hpp>
#include <circle/object.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

namespace circle {

class number_animation : public object
{
public: /*properties*/
    property<unit> from;
    property<unit> to;
    property<int> duration{250};
    property<easing_curve> easing{circle::easing::linear};
    property<int> loops{1};
    property<bool> running{false};

public: /*signals*/
    signal<> finished;

public:
    explicit number_animation() = default;
    explicit number_animation(property<unit>& target);

    void set_target(property<unit>& target);

    void start();
    void stop();

private:
    friend class animation_driver;
    void advance(int delta_ms);

    property<unit>* target_{};
    bool from_set_{};
    unit from_value_{};
    unit to_value_{};
    int elapsed_{};
    int current_loop_{};
};

} // namespace circle
