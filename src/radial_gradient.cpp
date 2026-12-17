#include "private/effect_source_proxy.hpp"
#include "private/gfx.hpp"
#include "private/texture_backend.hpp"
#include <circle/radial_gradient.hpp>
#include <cmath>
#include <include/core/SkBlendMode.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkShader.h>
#include <include/effects/SkGradient.h>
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
    return SkShaders::RadialGradient({0, 0}, 1, SkGradient{gradient_colors, {}},
                                     &unit_circle_to_item);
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

struct radial_gradient_impl
{
    detail::effect_source_proxy source;
    bool rendering{};
};

radial_gradient::radial_gradient()
    : impl_(std::make_unique<radial_gradient_impl>())
{
    horizontal_radius = BIND_EQ(width);
    vertical_radius = BIND_EQ(height);
    source.value_changed() += [this] {
        impl_->source.set_source(*source, [this] { redraw(); });
        redraw();
    };
    redraw_on(gradient, horizontal_offset, vertical_offset, horizontal_radius,
              vertical_radius, angle, cached);
}

radial_gradient::~radial_gradient() = default;

void radial_gradient::draw(gfx::context ctx)
{
    const float w = finite(*width);
    const float h = finite(*height);
    if (!ctx.canvas || w <= 0 || h <= 0 || impl_->rendering)
    {
        return;
    }

    // A non-positive radius maps to the 16384x ratio Qt uses for it.
    const auto effective_radius = [](float radius) {
        radius = finite(radius);
        return radius > 0 ? radius : 1.f / 32768.f;
    };
    // Qt rotates in texture coordinates normalized by the item size.
    auto unit_circle_to_item =
        SkMatrix::Scale(effective_radius(*horizontal_radius) / w,
                        effective_radius(*vertical_radius) / h);
    unit_circle_to_item.postRotate(finite(*angle));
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
