#pragma once

#include <circle/easing.hpp>
#include <circle/fwd.hpp>
#include <circle/object.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <functional>
#include <memory>

namespace circle {

class behavior;

class number_animation : public object
{
public:
    property<unit> from;
    property<unit> to;
    property<int> duration{250};
    property<easing_curve> easing{circle::easing::linear};
    property<int> loops{1};
    property<bool> running{false};

    signal<> finished;

    number_animation();
    explicit number_animation(circle::runtime& owner);
    explicit number_animation(property<unit>& target);
    number_animation(circle::runtime& owner, property<unit>& target);
    ~number_animation() override;

    void set_target(property<unit>& target);
    void start();
    void stop();

private:
    friend class behavior;
    struct state;
    std::shared_ptr<state> state_;
    void set_output(std::function<void(unit)> output);
    bool has_target() const;
    void restart(unit first, unit last);
    void begin();
    static void advance(const std::shared_ptr<state>& state, int delta_ms);
};

} // namespace circle
