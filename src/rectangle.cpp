#include <circle/rectangle.hpp>
#include <private/gfx.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>
#include <include/core/SkShader.h>
#include <include/effects/SkGradient.h>

#include <array>
#include <vector>

namespace circle {

struct rectangle_impl
{
    sk_sp<SkShader> cached_gradient_shader;

    void rebuild_gradient_shader(const circle::gradient& g, float bw,
                                 float rect_w, float rect_h);
};

void rectangle_impl::rebuild_gradient_shader(const circle::gradient& g,
                                             float bw, float rect_w,
                                             float rect_h)
{
    const auto& stops = g.stops();
    const auto size = stops.size();
    auto colors = std::vector<SkColor4f>(size);
    auto positions = std::vector<float>(size);

    auto it = stops.begin();
    for (auto i = std::size_t{}; i < size; ++i)
    {
        const auto c = it->color;
        colors[i] =
            SkColor4f{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f};
        positions[i] = it->position;
        ++it;
    }

    auto pts = std::array<SkPoint, 2>{};
    pts[0] = {bw, bw};
    pts[1] = (g.orientation() == circle::gradient::horizontal)
                 ? SkPoint{bw + rect_w, bw}
                 : SkPoint{bw, bw + rect_h};

    SkGradient::Colors gradColors(SkSpan(colors.data(), colors.size()),
                                  SkSpan(positions.data(), positions.size()),
                                  SkTileMode::kClamp);
    cached_gradient_shader =
        SkShaders::LinearGradient(pts.data(), SkGradient{gradColors, {}});
}

rectangle::rectangle() : impl_{std::make_unique<rectangle_impl>()}
{
    redraw_on(color, radius, antialiasing, gradient, border_color, border_width,
              width, height);
}

rectangle::~rectangle() = default;

void rectangle::invalidate()
{
    impl_->cached_gradient_shader = nullptr;
}

void rectangle::draw(gfx::context ctx)
{
    ctx.canvas->save();
    ctx.canvas->translate(render_x(), render_y());

    if (gradient->orientation() == gradient::none)
    {
        draw_inside_color(ctx);
    }
    else
    {
        draw_inside_gradient(ctx);
    }

    if (border_width > 0)
    {
        draw_border(ctx);
    }

    ctx.canvas->restore();
}

void rectangle::draw_inside_color(gfx::context ctx)
{
    auto paint = SkPaint{};
    paint.setAntiAlias(antialiasing);
    paint.setARGB(color->a, color->r, color->g, color->b);
    paint.setStyle(SkPaint::kFill_Style);

    const auto rect =
        SkRect::MakeXYWH(border_width, border_width, width - 2 * border_width,
                         height - 2 * border_width);
    const float r = std::max(0.f, static_cast<float>(radius) -
                                      static_cast<float>(border_width));
    const auto rrect = SkRRect::MakeRectXY(rect, r, r);
    ctx.canvas->drawRRect(rrect, paint);
}

void rectangle::draw_inside_gradient(gfx::context ctx)
{
    const auto bw = static_cast<float>(border_width);
    const auto rect_w = static_cast<float>(width) - 2 * bw;
    const auto rect_h = static_cast<float>(height) - 2 * bw;

    if (!impl_->cached_gradient_shader)
        impl_->rebuild_gradient_shader(*gradient, bw, rect_w, rect_h);

    auto paint = SkPaint{};
    paint.setShader(impl_->cached_gradient_shader);
    paint.setAntiAlias(antialiasing);

    const auto rect = SkRect::MakeXYWH(bw, bw, rect_w, rect_h);
    const float r = std::max(0.f, static_cast<float>(radius) - bw);
    const auto rrect = SkRRect::MakeRectXY(rect, r, r);
    ctx.canvas->drawRRect(rrect, paint);
}

void rectangle::draw_border(gfx::context ctx)
{
    const auto bw = static_cast<float>(border_width);
    const auto r = static_cast<float>(radius);
    const auto w = static_cast<float>(width);
    const auto h = static_cast<float>(height);

    const auto outer_rrect = SkRRect::MakeRectXY(SkRect::MakeWH(w, h), r, r);
    const auto inner_rrect =
        SkRRect::MakeRectXY(SkRect::MakeXYWH(bw, bw, w - 2 * bw, h - 2 * bw),
                            std::max(0.f, r - bw), std::max(0.f, r - bw));

    auto paint = SkPaint{};
    paint.setAntiAlias(antialiasing);
    paint.setARGB(border_color->a, border_color->r, border_color->g,
                  border_color->b);
    paint.setStyle(SkPaint::kFill_Style);

    ctx.canvas->save();
    ctx.canvas->clipRRect(outer_rrect, SkClipOp::kIntersect, antialiasing);
    ctx.canvas->clipRRect(inner_rrect, SkClipOp::kDifference, antialiasing);
    ctx.canvas->drawPaint(paint);
    ctx.canvas->restore();
}

} // namespace circle