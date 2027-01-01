#pragma once

#include <circle/export.hpp>

#include <compare>

// Version of these headers. CMakeLists.txt reads the numbers from here.
#define CIRCLE_VERSION_MAJOR 0
#define CIRCLE_VERSION_MINOR 1
#define CIRCLE_VERSION_PATCH 0

namespace circle {

struct version_number
{
    int major_number{};
    int minor_number{};
    int patch_number{};

    friend constexpr auto operator<=>(const version_number&,
                                      const version_number&) = default;
};

inline constexpr version_number header_version{
    CIRCLE_VERSION_MAJOR, CIRCLE_VERSION_MINOR, CIRCLE_VERSION_PATCH};

// Version of the loaded library. It differs from header_version in code that
// was compiled for another version, which then must not use the library.
CIRCLE_API version_number library_version();

} // namespace circle
