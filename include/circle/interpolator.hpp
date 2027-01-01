#pragma once

#include <circle/color.hpp>
#include <circle/geometry.hpp>

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace circle {

// How animations blend two values of a type. Numbers and types with a + b and
// a * float work as they are; specialize it for other types.
// Easing curves such as out_back pass a progress outside 0..1.
template <typename T>
struct interpolator
{
    T operator()(const T& from, const T& to, float progress) const
    {
        if constexpr (std::floating_point<T>)
        {
            return from + (to - from) * static_cast<T>(progress);
        }
        else if constexpr (std::integral<T> && !std::same_as<T, bool>)
        {
            using limits = std::numeric_limits<T>;
            const double first = static_cast<double>(from);
            const double value =
                std::round(first + (static_cast<double>(to) - first) *
                                       static_cast<double>(progress));
            return value >= static_cast<double>(limits::max()) ? limits::max()
                   : value <= static_cast<double>(limits::min())
                       ? limits::min()
                       : static_cast<T>(value);
        }
        else if constexpr (!std::same_as<T, bool> && !std::is_enum_v<T> &&
                           requires {
                               static_cast<T>(from * (1.0f - progress) +
                                              to * progress);
                           })
        {
            return static_cast<T>(from * (1.0f - progress) + to * progress);
        }
        else
        {
            static_assert(!std::same_as<T, T>,
                          "To animate this type give it a + b and a * float "
                          "or specialize circle::interpolator");
        }
    }
};

template <typename T>
T interpolate(const T& from, const T& to, float progress)
{
    return interpolator<T>{}(from, to, progress);
}

template <>
struct interpolator<color>
{
    color operator()(const color& from, const color& to, float progress) const
    {
        return {interpolate(from.r, to.r, progress),
                interpolate(from.g, to.g, progress),
                interpolate(from.b, to.b, progress),
                interpolate(from.a, to.a, progress)};
    }
};

template <>
struct interpolator<point>
{
    point operator()(const point& from, const point& to, float progress) const
    {
        return {interpolate(from.x, to.x, progress),
                interpolate(from.y, to.y, progress)};
    }
};

template <>
struct interpolator<size>
{
    size operator()(const size& from, const size& to, float progress) const
    {
        return {interpolate(from.width, to.width, progress),
                interpolate(from.height, to.height, progress)};
    }
};

template <>
struct interpolator<rect>
{
    rect operator()(const rect& from, const rect& to, float progress) const
    {
        return {interpolate(from.x, to.x, progress),
                interpolate(from.y, to.y, progress),
                interpolate(from.width, to.width, progress),
                interpolate(from.height, to.height, progress)};
    }
};

} // namespace circle
