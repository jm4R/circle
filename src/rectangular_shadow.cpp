#include <circle/rectangular_shadow.hpp>

#include <include/core/SkBlurTypes.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkMaskFilter.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>

#include <algorithm>

namespace circle {

namespace {

SkRRect make_rrect(SkRect rect, float radius)
{
    if (rect.width() <= 0 || rect.height() <= 0)
    {
        return SkRRect::MakeEmpty();
    }

    const float max_radius = std::min(rect.width(), rect.height()) / 2.0f;
    const float clamped_radius =
        std::max(0.0f, std::min(radius, max_radius));
    return SkRRect::MakeRectXY(rect, clamped_radius, clamped_radius);
}

float blur_radius_to_sigma(float radius)
{
    if (!(radius > 0.0f))
    {
        return 0.0f;
    }
    return radius * 0.57735f + 0.5f;
}

} // namespace

rectangular_shadow::rectangular_shadow()
{
    redraw_on(color, blur, spread, radius, offset_x, offset_y, cached,
              antialiasing, width, height);
}

void rectangular_shadow::draw(gfx::context ctx)
{
    const float w = static_cast<float>(*width);
    const float h = static_cast<float>(*height);
    if (!ctx.canvas || w <= 0.0f || h <= 0.0f)
    {
        return;
    }

    const float s = std::max(0.0f, static_cast<float>(*spread));
    const float x = static_cast<float>(*offset_x) - s;
    const float y = static_cast<float>(*offset_y) - s;
    const auto rect = SkRect::MakeXYWH(x, y, w + 2.0f * s, h + 2.0f * s);
    const auto rrect = make_rrect(rect, static_cast<float>(*radius) + s);

    const circle::color c = color;
    auto paint = SkPaint{};
    paint.setAntiAlias(antialiasing);
    paint.setColor(SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity),
                                  c.r, c.g, c.b));
    paint.setStyle(SkPaint::kFill_Style);

    const float sigma = blur_radius_to_sigma(static_cast<float>(*blur));
    if (sigma > 0.0f)
    {
        paint.setMaskFilter(
            SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, sigma, true));
    }

    ctx.canvas->drawRRect(rrect, paint);
}

} // namespace circle
