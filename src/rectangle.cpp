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
    radius.value_changed().connect([this](unit v) {
        radius_top_left = v;
        radius_top_right = v;
        radius_bottom_right = v;
        radius_bottom_left = v;
    });
    redraw_on(color, radius_top_left, radius_top_right, radius_bottom_right,
              radius_bottom_left, antialiasing, gradient, border_color,
              border_width, width, height);
}

rectangle::~rectangle() = default;

void rectangle::invalidate()
{
    impl_->cached_gradient_shader = nullptr;
}

void rectangle::draw(gfx::context ctx)
{
    if (gradient->orientation() == gradient::none)
    {
        draw_inside_color(ctx);
    }
    else
    {
        draw_inside_gradient(ctx);
    }

    if (border_width > 0 && width > 0 && height > 0)
    {
        draw_border(ctx);
    }
}

static SkRRect make_rrect(SkRect rect, float tl, float tr, float br, float bl)
{
    const float w = rect.width();
    const float h = rect.height();
    if (w <= 0 || h <= 0)
    {
        return SkRRect::MakeEmpty();
    }
    const float f =
        std::min({1.f, w / std::max(1.f, tl + tr), h / std::max(1.f, tr + br),
                  w / std::max(1.f, br + bl), h / std::max(1.f, bl + tl)});
    SkVector radii[4] = {
        {tl * f, tl * f}, {tr * f, tr * f}, {br * f, br * f}, {bl * f, bl * f}};
    SkRRect rrect;
    rrect.setRectRadii(rect, radii);
    return rrect;
}

void rectangle::draw_inside_color(gfx::context ctx)
{
    auto paint = SkPaint{};
    paint.setAntiAlias(antialiasing);
    paint.setARGB(gfx::apply_opacity(color->a, ctx.opacity), color->r, color->g,
                  color->b);
    paint.setStyle(SkPaint::kFill_Style);

    const auto bw = static_cast<float>(border_width);
    const auto rect = SkRect::MakeXYWH(bw, bw, width - 2 * bw, height - 2 * bw);
    const auto rrect = make_rrect(
        rect, std::max(0.f, static_cast<float>(radius_top_left) - bw),
        std::max(0.f, static_cast<float>(radius_top_right) - bw),
        std::max(0.f, static_cast<float>(radius_bottom_right) - bw),
        std::max(0.f, static_cast<float>(radius_bottom_left) - bw));
    ctx.canvas->drawRRect(rrect, paint);
}

void rectangle::draw_inside_gradient(gfx::context ctx)
{
    const auto bw = static_cast<float>(border_width);
    const auto rect_w = static_cast<float>(width) - 2 * bw;
    const auto rect_h = static_cast<float>(height) - 2 * bw;

    if (!impl_->cached_gradient_shader)
    {
        impl_->rebuild_gradient_shader(*gradient, bw, rect_w, rect_h);
    }

    auto paint = SkPaint{};
    paint.setShader(impl_->cached_gradient_shader);
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    paint.setAntiAlias(antialiasing);

    const auto rect = SkRect::MakeXYWH(bw, bw, rect_w, rect_h);
    const auto rrect = make_rrect(
        rect, std::max(0.f, static_cast<float>(radius_top_left) - bw),
        std::max(0.f, static_cast<float>(radius_top_right) - bw),
        std::max(0.f, static_cast<float>(radius_bottom_right) - bw),
        std::max(0.f, static_cast<float>(radius_bottom_left) - bw));
    ctx.canvas->drawRRect(rrect, paint);
}

void rectangle::draw_border(gfx::context ctx)
{
    const auto bw = static_cast<float>(border_width);
    const auto w = static_cast<float>(width);
    const auto h = static_cast<float>(height);
    const auto tl = static_cast<float>(radius_top_left);
    const auto tr = static_cast<float>(radius_top_right);
    const auto br = static_cast<float>(radius_bottom_right);
    const auto bl = static_cast<float>(radius_bottom_left);

    const auto outer_rrect = make_rrect(SkRect::MakeWH(w, h), tl, tr, br, bl);
    const auto inner_rrect =
        make_rrect(SkRect::MakeXYWH(bw, bw, w - 2 * bw, h - 2 * bw),
                   std::max(0.f, tl - bw), std::max(0.f, tr - bw),
                   std::max(0.f, br - bw), std::max(0.f, bl - bw));

    auto paint = SkPaint{};
    paint.setAntiAlias(antialiasing);
    paint.setARGB(gfx::apply_opacity(border_color->a, ctx.opacity),
                  border_color->r, border_color->g, border_color->b);
    paint.setStyle(SkPaint::kFill_Style);

    ctx.canvas->save();
    ctx.canvas->clipRRect(outer_rrect, SkClipOp::kIntersect, antialiasing);
    ctx.canvas->clipRRect(inner_rrect, SkClipOp::kDifference, antialiasing);
    ctx.canvas->drawPaint(paint);
    ctx.canvas->restore();
}

} // namespace circle