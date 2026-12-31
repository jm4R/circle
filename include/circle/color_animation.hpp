#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/number_animation.hpp>
#include <circle/property_animation.hpp>

namespace circle {

// QML ColorAnimation: interpolates red, green, blue and alpha linearly in
// sRGB through `easing`.
using color_animation = property_animation<color>;

// QML PauseAnimation: does nothing for `duration` milliseconds, typically
// between the steps of a sequential_animation.
class CIRCLE_API pause_animation : public number_animation
{
public:
    pause_animation();
    explicit pause_animation(circle::runtime& owner);
};

} // namespace circle
