#include <circle/rectangular_glow.hpp>

#include <algorithm>
#include <cmath>
#include <include/core/SkBlurTypes.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkMaskFilter.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>

namespace circle {
namespace {
float finite(float value)
{
    return std::isfinite(value) ? value : 0.f;
}
} // namespace

rectangular_glow::rectangular_glow()
{
    corner_radius = BIND_EQ(glow_radius);
    redraw_on(color, glow_radius, spread, corner_radius, cached, width, height);
}

void rectangular_glow::draw(gfx::context ctx)
{
    const float w = finite(*width);
    const float h = finite(*height);
    if (!ctx.canvas || w <= 0 || h <= 0)
    {
        return;
    }

    const float radius = std::clamp(finite(*glow_radius), 0.f, 16384.f);
    const float strength = std::clamp(finite(*spread), 0.f, 1.f);
    const float solid = radius * strength;
    const float blur = radius - solid;
    const auto bounds =
        SkRect::MakeXYWH(-solid, -solid, w + solid * 2, h + solid * 2);
    const float base_corner = std::max(0.f, finite(*corner_radius) - radius);
    const float corner = std::min(
        base_corner + solid, std::min(bounds.width(), bounds.height()) * .5f);

    SkPaint paint;
    paint.setAntiAlias(true);
    const auto c = *color;
    paint.setColor(
        SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity), c.r, c.g, c.b));
    if (blur > 0)
    {
        // Three sigma approximately reaches glow_radius after the solid spread.
        paint.setMaskFilter(
            SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, blur / 3.f, true));
    }
    ctx.canvas->drawRRect(SkRRect::MakeRectXY(bounds, corner, corner), paint);
}

} // namespace circle
