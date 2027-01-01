#pragma once

#include <cstdint>
#include <memory>

class SkCanvas;
class SkTypeface;

namespace circle { class runtime; }

namespace circle::gfx {

class render_device;

// What draw() paints with. Canvas paints without Skia.
struct context
{
    SkCanvas* canvas{};
    float opacity{1.0f};
    float device_pixel_ratio{1.0f};

private:
    friend struct context_access;
    circle::runtime* runtime_{};
    std::shared_ptr<render_device> device_;
};

inline float clamp_opacity(float opacity)
{
    if (!(opacity > 0.0f))
    {
        return 0.0f;
    }
    if (opacity >= 1.0f)
    {
        return 1.0f;
    }
    return opacity;
}

inline std::uint8_t apply_opacity(std::uint8_t alpha, float opacity)
{
    return static_cast<std::uint8_t>(alpha * clamp_opacity(opacity) + 0.5f);
}

struct font_context
{
    SkTypeface* typeface{};
    float size{12.0f};
    // The font has no italics, so the upright glyphs have to lean.
    bool oblique{};
};

} // namespace circle::gfx
