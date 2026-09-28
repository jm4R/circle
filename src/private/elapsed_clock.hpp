#pragma once

#include <chrono>

namespace circle::detail {

inline std::chrono::milliseconds elapsed_milliseconds(
    std::chrono::steady_clock::time_point& previous,
    std::chrono::steady_clock::time_point now)
{
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(now - previous);
    previous += elapsed;
    return elapsed;
}

} // namespace circle::detail
