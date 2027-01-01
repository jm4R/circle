#include "private/effect_source_proxy.hpp"
#include "private/gfx.hpp"
#include "private/render_device.hpp"
#include "private/source_layer.hpp"
#include "private/texture_backend.hpp"
#include <algorithm>
#include <circle/drop_shadow.hpp>
#include <cmath>
#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/effects/SkImageFilters.h>
#include <include/effects/SkRuntimeEffect.h>
#include <stdexcept>

namespace circle {
namespace {
float finite(float value, float fallback = 0)
{
    return std::isfinite(value) ? value : fallback;
}

sk_sp<SkSurface> surface_for(rect area, const gfx::context& ctx)
{
    const float dpr = ctx.device_pixel_ratio;
    if (!std::isfinite(dpr) || dpr <= 0 || area.empty() ||
        !std::isfinite(area.x) || !std::isfinite(area.y) ||
        !std::isfinite(area.width) || !std::isfinite(area.height) ||
        area.width * dpr > 16384 || area.height * dpr > 16384 ||
        std::ceil(area.width * dpr) * std::ceil(area.height * dpr) > 16777216)
    {
        return nullptr;
    }
    auto surface = gfx::make_surface(ctx, detail::pixel_count(area.width, dpr),
                                     detail::pixel_count(area.height, dpr));
    if (surface)
    {
        surface->getCanvas()->clear(SK_ColorTRANSPARENT);
        surface->getCanvas()->scale(dpr, dpr);
        surface->getCanvas()->translate(-area.x, -area.y);
    }
    return surface;
}

sk_sp<SkShader> shader_for(const gfx::texture& texture, rect destination)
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

const SkRuntimeEffect* composition()
{
    static const auto effect = SkRuntimeEffect::MakeForShader(SkString(R"(
        uniform shader foreground;
        uniform shader blurredAlpha;
        uniform float4 glowColor;
        uniform float spread;
        half4 main(float2 p) {
            half4 c = foreground.eval(p);
            float glow = min(1.0, blurredAlpha.eval(p).a /
                                  max(0.0001, 1.0 - spread));
            float behind = glow * (1.0 - c.a);
            c.rgb += glowColor.rgb * behind;
            c.a += glowColor.a * behind;
            return clamp(c, half4(0), half4(c.a, c.a, c.a, c.a));
        }
    )"));
    if (!effect.effect)
    {
        throw std::runtime_error(effect.errorText.c_str());
    }
    return effect.effect.get();
}
} // namespace

struct drop_shadow_impl
{
    detail::effect_source_proxy source;
    gfx::texture output;
    gfx::texture input;
    rect input_bounds;
    size source_size;
    size target;
    float pixel_ratio{1};
    std::uint64_t parameters{1};
    std::uint64_t rendered_parameters{};
    bool rendering{};
};

drop_shadow::drop_shadow() : impl_(std::make_unique<drop_shadow_impl>())
{
    source.value_changed() += [this] {
        impl_->source.set_source(*source, [this] { redraw(); });
        invalidate();
        redraw();
    };
    radius = BIND((samples, count), std::max(0, count / 2));
    redraw_on(color, radius, spread, horizontal_offset, vertical_offset,
              transparent_border, cached, samples);
}

drop_shadow::~drop_shadow() = default;

void drop_shadow::invalidate()
{
    if (impl_)
    {
        ++impl_->parameters;
    }
}

void drop_shadow::draw(gfx::context ctx)
{
    item_ptr input_item = *source;
    if (!input_item || impl_->rendering)
    {
        return;
    }
    for (item* ancestor = this; ancestor; ancestor = ancestor->parent().get())
    {
        if (ancestor == input_item.get())
        {
            return;
        }
    }

    input_item->polish_tree();
    const size source_size{*input_item->width, *input_item->height};
    const size target{*width, *height};
    if (!ctx.canvas || source_size.width <= 0 || source_size.height <= 0 ||
        target.width <= 0 || target.height <= 0)
    {
        return;
    }

    struct guard
    {
        bool& active;
        explicit guard(bool& value) : active(value) { active = true; }
        ~guard() { active = false; }
    } rendering(impl_->rendering);

    const float blur_radius = std::clamp(finite(*radius), 0.f, 16384.f);
    const float offset_x =
        std::clamp(finite(*horizontal_offset), -16384.f, 16384.f);
    const float offset_y =
        std::clamp(finite(*vertical_offset), -16384.f, 16384.f);
    const float padding_x =
        transparent_border ? blur_radius + std::abs(offset_x) : 0.f;
    const float padding_y =
        transparent_border ? blur_radius + std::abs(offset_y) : 0.f;
    const rect bounds{-padding_x, -padding_y, target.width + padding_x * 2,
                      target.height + padding_y * 2};
    const bool padded = !(bounds == rect{0, 0, target.width, target.height});
    const rect area = detail::pixel_aligned(bounds, ctx.device_pixel_ratio);
    const float sx = source_size.width / target.width;
    const float sy = source_size.height / target.height;
    const auto input =
        impl_->source.get(ctx, padded ? detail::scaled(area, sx, sy) : rect{});
    if (!input)
    {
        return;
    }
    const rect destination{input.bounds.x / sx, input.bounds.y / sy,
                           input.bounds.width / sx, input.bounds.height / sy};

    if (!cached || !impl_->output || !impl_->input.shares_storage_with(input) ||
        !(impl_->input_bounds == input.bounds) ||
        !(impl_->source_size == source_size) || !(impl_->target == target) ||
        impl_->pixel_ratio != ctx.device_pixel_ratio ||
        impl_->rendered_parameters != impl_->parameters ||
        gfx::texture_access::device(impl_->output) != gfx::device_of(ctx))
    {
        auto blurred_surface = surface_for(area, ctx);
        auto output_surface = surface_for(area, ctx);
        if (!blurred_surface || !output_surface)
        {
            return;
        }
        SkPaint blur;
        if (blur_radius > 0)
        {
            blur.setImageFilter(SkImageFilters::Blur(
                blur_radius / 3.f, blur_radius / 3.f, nullptr));
        }
        blurred_surface->getCanvas()->drawImageRect(
            gfx::texture_access::image(input),
            SkRect::MakeXYWH(destination.x + offset_x, destination.y + offset_y,
                             destination.width, destination.height),
            SkSamplingOptions(SkFilterMode::kLinear), &blur);
        const auto blurred = gfx::texture_access::make(
            blurred_surface->makeImageSnapshot(), area, gfx::device_of(ctx));

        SkRuntimeShaderBuilder builder(sk_ref_sp(composition()));
        builder.child("foreground") = shader_for(input, destination);
        builder.child("blurredAlpha") = shader_for(blurred, area);
        const auto c = *color;
        const float alpha = c.a / 255.f;
        builder.uniform("glowColor") =
            SkV4{c.r / 255.f * alpha, c.g / 255.f * alpha, c.b / 255.f * alpha,
                 alpha};
        builder.uniform("spread") = std::clamp(finite(*spread), 0.f, 1.f);
        SkPaint paint;
        paint.setShader(builder.makeShader());
        output_surface->getCanvas()->drawPaint(paint);

        impl_->output = gfx::texture_access::make(
            output_surface->makeImageSnapshot(), area, gfx::device_of(ctx));
        impl_->input = input;
        impl_->input_bounds = input.bounds;
        impl_->source_size = source_size;
        impl_->target = target;
        impl_->pixel_ratio = ctx.device_pixel_ratio;
        impl_->rendered_parameters = impl_->parameters;
    }
    detail::draw_effect(ctx, impl_->output, area);
}

} // namespace circle
