#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/number_animation.hpp>

#include <memory>
#include <optional>

namespace circle {

// QML ColorAnimation: interpolates red, green, blue and alpha linearly in
// sRGB through `easing`. An unset `from` starts at the target's current
// value. It is a number_animation driving a hidden 0..1 progress, so it
// composes in groups like any animation; use only the members declared here
// (and duration, easing, loops), not the numeric from/to/set_target.
class CIRCLE_API color_animation : public number_animation
{
public:
    property<std::optional<circle::color>> from;
    property<circle::color> to;

    color_animation();
    explicit color_animation(circle::runtime& owner);
    explicit color_animation(property<circle::color>& target);
    ~color_animation() override;

    void set_target(property<circle::color>& target);

private:
    struct color_state;
    void attach();
    std::shared_ptr<color_state> color_state_;
};

// QML PauseAnimation: does nothing for `duration` milliseconds, typically
// between the steps of a sequential_animation.
class CIRCLE_API pause_animation : public number_animation
{
public:
    pause_animation();
    explicit pause_animation(circle::runtime& owner);
};

} // namespace circle
