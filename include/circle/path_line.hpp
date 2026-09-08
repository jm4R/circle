#pragma once

#include <circle/fwd.hpp>

#include <optional>

namespace circle {

struct path_line
{
    unit x{};
    unit y{};
    std::optional<unit> relative_x;
    std::optional<unit> relative_y;

    bool operator==(const path_line& other) const
    {
        return x == other.x && y == other.y &&
               relative_x == other.relative_x &&
               relative_y == other.relative_y;
    }
};

} // namespace circle
