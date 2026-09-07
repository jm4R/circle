#pragma once

#include <circle/fwd.hpp>

namespace circle {

struct point
{
    unit x{}, y{};
    bool operator==(const point& b) const { return x == b.x && y == b.y; }
};

struct size
{
    unit width{}, height{};
    bool operator==(const size& b) const
    {
        return width == b.width && height == b.height;
    }
};

struct rect
{
    unit x{}, y{}, width{}, height{};
    bool operator==(const rect& b) const
    {
        return x == b.x && y == b.y && width == b.width && height == b.height;
    }
    bool empty() const { return width <= 0 || height <= 0; }
};

} // namespace circle
