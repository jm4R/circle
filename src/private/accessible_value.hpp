#pragma once

#include <cmath>
#include <cstdio>
#include <string>

namespace circle::detail {

// Shortest round-trippable-enough decimal for assistive technology values.
inline std::string accessible_number(double value)
{
    if (std::isnan(value))
    {
        return {};
    }
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.6g", value);
    return buffer;
}

} // namespace circle::detail
