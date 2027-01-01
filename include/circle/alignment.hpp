#pragma once

#include <cstdint>
#include <type_traits>

namespace circle {

// Qt::AlignmentFlag, split by axis so that an item takes only values that it
// supports. All of them combine with | into the alignment of a layout hint.
enum horizontal_alignment : std::uint32_t
{
    align_left = 1u << 0,
    align_hcenter = 1u << 1,
    align_right = 1u << 2
};

enum vertical_alignment : std::uint32_t
{
    align_top = 1u << 3,
    align_vcenter = 1u << 4,
    align_bottom = 1u << 5
};

// Values for layout hints only.
enum layout_alignment : std::uint32_t
{
    align_none = 0,
    align_baseline = 1u << 6,
    align_center = (1u << 1) | (1u << 4)
};

namespace detail {
template <typename T>
concept alignment_value = std::is_same_v<T, horizontal_alignment> ||
                          std::is_same_v<T, vertical_alignment> ||
                          std::is_same_v<T, layout_alignment>;
} // namespace detail

template <detail::alignment_value Left, detail::alignment_value Right>
constexpr std::uint32_t operator|(Left left, Right right)
{
    return static_cast<std::uint32_t>(left) | static_cast<std::uint32_t>(right);
}

} // namespace circle
