#pragma once

#include <circle/export.hpp>

#include <circle/animation.hpp>
#include <circle/easing.hpp>
#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <functional>
#include <limits>
#include <memory>

namespace circle {

template <typename T>
class behavior;
class flickable;
template <typename T>
class property_animation;

class CIRCLE_API number_animation : public animation
{
public:
    property<unit> from{std::numeric_limits<unit>::quiet_NaN()};
    property<unit> to;
    property<int> duration{250};
    property<easing_curve> easing{circle::easing::linear};
    number_animation();
    explicit number_animation(circle::runtime& owner);
    explicit number_animation(property<unit>& target);
    number_animation(circle::runtime& owner, property<unit>& target);
    ~number_animation() override;

    void set_target(property<unit>& target);
    void start() override;
    void stop() override;

private:
    template <typename>
    friend class behavior;
    friend class flickable;
    friend class transition;
    template <typename>
    friend class property_animation;
    friend class pause_animation;
    struct state;
    std::shared_ptr<state> state_;
    int accepted_duration_{250};
    // prepare runs whenever playback begins, before the first sample.
    void set_output(std::function<void(unit)> output,
                    std::function<void()> prepare = {});
    bool has_target() const;
    void restart(unit first, unit last);
    void begin();
    static void advance(const std::shared_ptr<state>& state, int delta_ms);
    std::int64_t total_time() const override;
    std::int64_t remaining_time() const override;
    void advance_managed(int delta_ms) override;
};

} // namespace circle
