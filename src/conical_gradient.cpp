#include "private/effect_source_proxy.hpp"
#include "private/gfx.hpp"
#include "private/texture_backend.hpp"
#include <circle/conical_gradient.hpp>
#include <cmath>
#include <include/core/SkBlendMode.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkShader.h>
#include <include/effects/SkGradient.h>
#include <include/effects/SkRuntimeEffect.h>
#include <vector>

namespace circle {
namespace {
float finite(float value, float fallback = 0)
{
    return std::isfinite(value) ? value : fallback;
}

sk_sp<SkShader> gradient_shader(const circle::gradient& gradient,
                                const SkMatrix& unit_circle_to_item)
{
    const auto& stops = gradient.stops();
    if (stops.empty())
    {
        return nullptr;
    }
    std::vector<SkColor4f> colors;
    std::vector<float> positions;
    colors.reserve(stops.size());
    positions.reserve(stops.size());
    for (const auto& stop : stops)
    {
        const auto c = stop.color;
        colors.push_back({c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f});
        positions.push_back(stop.position);
    }
    const SkGradient::Colors gradient_colors(
        SkSpan(colors.data(), colors.size()),
        SkSpan(positions.data(), positions.size()), SkTileMode::kClamp);
    const SkPoint points[] = {{0, 0}, {1, 0}};
    auto ramp =
        SkShaders::LinearGradient(points, SkGradient{gradient_colors, {}});
    // Explicit quadrants avoid GPU atan2 sign errors on the sweep axes.
    static const auto effect = SkRuntimeEffect::MakeForShader(SkString(R"(
        uniform shader ramp;
        half4 main(float2 p) {
            float angle = 0;
            if (abs(p.x) > abs(p.y)) {
                angle = atan(p.y / p.x);
                if (p.x < 0) {
                    angle += p.y < 0 ? -3.141592653589793 : 3.141592653589793;
                }
            } else if (p.y != 0) {
                angle = atan(-p.x / p.y) +
                        (p.y < 0 ? -1.570796326794897 : 1.570796326794897);
            }
            float t = angle * 0.159154943091895;
            if (t < 0) {
                t += 1;
            }
            return ramp.eval(float2(t, 0));
        }
    )"));
    if (!ramp || !effect.effect)
    {
        return nullptr;
    }
    SkRuntimeShaderBuilder builder(effect.effect);
    builder.child("ramp") = std::move(ramp);
    return builder.makeShader(&unit_circle_to_item);
}

sk_sp<SkShader> mask_shader(const gfx::texture& texture, rect destination)
{
    if (!texture || destination.empty())
    {
        return nullptr;
    }
    const auto matrix = SkMatrix::RectToRect(
        SkRect::MakeWH(texture.width(), texture.height()),
        SkRect::MakeXYWH(destination.x, destination.y, destination.width,
                         destination.height));
    return gfx::texture_access::image(texture)->makeShader(
        SkTileMode::kDecal, SkTileMode::kDecal,
        SkSamplingOptions(SkFilterMode::kLinear), matrix);
}
} // namespace

struct conical_gradient_impl
{
    detail::effect_source_proxy source;
    bool rendering{};
};

conical_gradient::conical_gradient()
    : impl_(std::make_unique<conical_gradient_impl>())
{
    source.value_changed() += [this] {
        impl_->source.set_source(*source, [this] { redraw(); });
        redraw();
    };
    redraw_on(gradient, horizontal_offset, vertical_offset, angle, cached);
}

conical_gradient::~conical_gradient() = default;

void conical_gradient::draw(gfx::context ctx)
{
    const float w = finite(*width);
    const float h = finite(*height);
    if (!ctx.canvas || w <= 0 || h <= 0 || impl_->rendering)
    {
        return;
    }

    auto unit_circle_to_item = SkMatrix::RotateDeg(finite(*angle) - 90);
    unit_circle_to_item.postScale(w, h);
    unit_circle_to_item.postTranslate(w / 2 + finite(*horizontal_offset),
                                      h / 2 + finite(*vertical_offset));

    auto shader = gradient_shader(*gradient, unit_circle_to_item);
    if (!shader)
    {
        return;
    }

    if (item_ptr mask_item = *source)
    {
        for (item* ancestor = this; ancestor;
             ancestor = ancestor->parent().get())
        {
            if (ancestor == mask_item.get())
            {
                return;
            }
        }
        mask_item->polish_tree();
        const size source_size{*mask_item->width, *mask_item->height};
        if (source_size.width <= 0 || source_size.height <= 0)
        {
            return;
        }

        struct guard
        {
            bool& active;
            explicit guard(bool& value) : active(value) { active = true; }
            ~guard() { active = false; }
        } rendering(impl_->rendering);

        const auto input = impl_->source.get(ctx);
        const float sx = w / source_size.width;
        const float sy = h / source_size.height;
        auto mask = mask_shader(
            input, rect{input.bounds.x * sx, input.bounds.y * sy,
                        input.bounds.width * sx, input.bounds.height * sy});
        if (!mask)
        {
            return;
        }
        shader = SkShaders::Blend(SkBlendMode::kDstIn, std::move(shader),
                                  std::move(mask));
    }

    SkPaint paint;
    paint.setShader(std::move(shader));
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    ctx.canvas->drawRect(SkRect::MakeWH(w, h), paint);
}

} // namespace circle
