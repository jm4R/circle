#pragma once
#include <circle/animation_group.hpp>

namespace circle {
class parallel_animation : public animation_group
{
public:
    parallel_animation() : animation_group{true} {}
    explicit parallel_animation(circle::runtime& owner)
        : animation_group{owner, true}
    {
    }
};
} // namespace circle
