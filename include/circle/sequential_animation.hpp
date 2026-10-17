#pragma once

#include <circle/animation_group.hpp>
#include <circle/export.hpp>

namespace circle {
class CIRCLE_API sequential_animation : public animation_group
{
public:
    sequential_animation() : animation_group{false} {}
    explicit sequential_animation(circle::runtime& owner)
        : animation_group{owner, false}
    {
    }
};
} // namespace circle
