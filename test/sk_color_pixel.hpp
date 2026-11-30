#pragma once

#include <include/core/SkImageInfo.h>

// SkColor is a native-endian ARGB word, which is BGRA in memory on every
// supported target, whereas kN32 is RGBA on some platforms (e.g. macOS).
inline SkImageInfo sk_color_pixel_info()
{
    return SkImageInfo::Make(1, 1, kBGRA_8888_SkColorType, kPremul_SkAlphaType);
}
