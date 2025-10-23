#pragma once

#include <cstdint>

namespace circle {

class color
{
public:
    explicit color() = default;
    constexpr color(std::uint8_t r, std::uint8_t g, std::uint8_t b,
                    std::uint8_t a = 0xff) noexcept
        : r{r}, g{g}, b{b}, a{a}
    {
    }
    constexpr color(std::uint32_t rgb) noexcept
        : color((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, (rgb >> 0) & 0xff)
    {
    }

    bool operator==(color other) const
    {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }

    std::uint8_t r{0xff};
    std::uint8_t g{0xff};
    std::uint8_t b{0xff};
    std::uint8_t a{0xff};
};

inline constexpr color black = 0x000000;
inline constexpr color white = 0xffffff;
inline constexpr color red = 0xff0000;
inline constexpr color green = 0x00ff00;
inline constexpr color blue = 0x0000ff;
inline constexpr color cyan = 0x00ffff;
inline constexpr color magenta = 0xff00ff;
inline constexpr color yellow = 0xffff00;

} // namespace circle
