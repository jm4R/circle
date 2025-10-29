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

    constexpr bool operator==(color other) const
    {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }

    constexpr bool is_transparent() const
    {
        return a == 0x00;
    }

    constexpr bool is_opaque() const
    {
        return a == 0xff;
    }

    std::uint8_t r{0xff};
    std::uint8_t g{0xff};
    std::uint8_t b{0xff};
    std::uint8_t a{0xff};
};

constexpr color argb(std::uint32_t val)
{
    return color((val >> 16) & 0xff, (val >> 8) & 0xff, (val >> 0) & 0xff,
                 (val >> 24) & 0xff);
}

inline constexpr color black = 0x000000;
inline constexpr color white = 0xffffff;
inline constexpr color red = 0xff0000;
inline constexpr color green = 0x00ff00;
inline constexpr color blue = 0x0000ff;
inline constexpr color cyan = 0x00ffff;
inline constexpr color magenta = 0xff00ff;
inline constexpr color yellow = 0xffff00;

} // namespace circle
