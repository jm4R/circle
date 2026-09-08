#pragma once

#include <circle/fwd.hpp>

namespace circle {

struct path_angle_arc
{
    unit center_x{};
    unit center_y{};
    unit radius_x{};
    unit radius_y{};
    unit start_angle{};
    unit sweep_angle{};
    bool move_to_start{true};

    bool operator==(const path_angle_arc& other) const
    {
        return center_x == other.center_x && center_y == other.center_y &&
               radius_x == other.radius_x && radius_y == other.radius_y &&
               start_angle == other.start_angle &&
               sweep_angle == other.sweep_angle &&
               move_to_start == other.move_to_start;
    }
};

} // namespace circle
