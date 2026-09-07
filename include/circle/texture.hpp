#pragma once

#include <circle/geometry.hpp>
#include <include/core/SkImage.h>

namespace circle::gfx {

// Immutable pixels shared by layers, source items and effects.
struct texture
{
    sk_sp<SkImage> image;
    rect bounds;
    explicit operator bool() const { return image != nullptr; }
};

} // namespace circle::gfx
