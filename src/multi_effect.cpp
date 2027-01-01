#include "private/effect_source_proxy.hpp"
#include "private/render_device.hpp"
#include "private/source_layer.hpp"
#include "private/texture_backend.hpp"
#include <circle/multi_effect.hpp>

#include <algorithm>
#include <cmath>
#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>
#include <include/effects/SkImageFilters.h>
#include <include/effects/SkRuntimeEffect.h>
#include <stdexcept>

namespace circle {
namespace {
float finite(float v, float fallback = 0)
{
    return std::isfinite(v) ? v : fallback;
}
float amount(float v)
{
    return std::clamp(finite(v), 0.f, 1.f);
}

sk_sp<SkSurface> surface_for(rect area, const gfx::context& ctx)
{
    const auto dpr = ctx.device_pixel_ratio;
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

sk_sp<SkShader> shader_for(const gfx::texture& image, rect destination)
{
    if (!image || destination.empty())
    {
        return nullptr;
    }
    auto matrix = SkMatrix::RectToRect(
        SkRect::MakeWH(image.width(), image.height()),
        SkRect::MakeXYWH(destination.x, destination.y, destination.width,
                         destination.height));
    return gfx::texture_access::image(image)->makeShader(
        SkTileMode::kDecal, SkTileMode::kDecal,
        SkSamplingOptions(SkFilterMode::kLinear), matrix);
}

gfx::texture blurred(const gfx::texture& image, rect destination, rect area,
                     float sigma, const gfx::context& ctx)
{
    auto surface = surface_for(area, ctx);
    if (!surface)
    {
        return {};
    }
    SkPaint paint;
    if (sigma > 0)
    {
        paint.setImageFilter(SkImageFilters::Blur(sigma, sigma, nullptr));
    }
    surface->getCanvas()->drawImageRect(
        gfx::texture_access::image(image),
        SkRect::MakeXYWH(destination.x, destination.y, destination.width,
                         destination.height),
        SkSamplingOptions(SkFilterMode::kLinear), &paint);
    return gfx::texture_access::make(surface->makeImageSnapshot(), area,
                                     gfx::device_of(ctx));
}

const SkRuntimeEffect* composition()
{
    // Premultiplied color throughout; mask alpha gates the final composite.
    static const auto effect = SkRuntimeEffect::MakeForShader(SkString(R"(
        uniform shader foreground;
        uniform shader shadow;
        uniform shader maskImage;
        uniform float contrast;
        uniform float brightness;
        uniform float saturation;
        uniform float4 tint;
        uniform float4 shadowTint;
        uniform float shadowEnabled;
        uniform float maskEnabled;
        uniform float inverted;
        uniform float4 thresholds;
        half4 main(float2 p) {
            half4 c = foreground.eval(p);
            float3 adjusted = c.rgb * (1 + contrast)
                            + c.a * (brightness - contrast * 0.5);
            float luminance = dot(adjusted, float3(0.299, 0.587, 0.114));
            float3 tinted = mix(adjusted, luminance * tint.rgb, tint.a);
            c.rgb = half3(mix(float3(luminance), tinted, 1 + saturation));
            if (shadowEnabled > 0) {
                float coverage = (1 - c.a) * shadow.eval(p).a;
                c = half4(mix(float4(c), shadowTint, coverage));
            }
            if (maskEnabled > 0) {
                float a = maskImage.eval(p).a;
                float low = smoothstep(thresholds.x, thresholds.y, a);
                float high = smoothstep(thresholds.z, thresholds.w, 1 - a);
                float coverage = low * high;
                c *= half(mix(coverage, 1 - coverage, inverted));
            }
            return clamp(c, half4(0), half4(c.a, c.a, c.a, 1));
        }
    )"));
    if (!effect.effect)
    {
        throw std::runtime_error(effect.errorText.c_str());
    }
    return effect.effect.get();
}
} // namespace

struct multi_effect_impl
{
    detail::effect_source_proxy source;
    detail::effect_source_proxy mask;
    gfx::texture output;
    gfx::texture input_image;
    gfx::texture mask_image;
    rect input_bounds;
    size source_size;
    size target;
    float pixel_ratio{1.f};
    std::uint64_t parameters{1};
    std::uint64_t rendered_parameters{};
    bool rendering{};
};

multi_effect::multi_effect() : impl_(std::make_unique<multi_effect_impl>())
{
    source.value_changed() += [this] {
        impl_->source.set_source(*source, [this] { redraw(); });
        invalidate();
        redraw();
    };
    mask_source.value_changed() += [this] {
        impl_->mask.set_source(*mask_source, [this] { redraw(); });
        invalidate();
        redraw();
    };
    redraw_on(auto_padding_enabled, padding_rect, blur_enabled, blur, blur_max,
              blur_multiplier, shadow_enabled, shadow_color, shadow_opacity,
              shadow_blur, shadow_horizontal_offset, shadow_vertical_offset,
              shadow_scale, brightness, contrast, saturation, colorization,
              colorization_color, mask_enabled, mask_threshold_min,
              mask_threshold_max, mask_spread_at_min, mask_spread_at_max,
              mask_inverted);
    auto geometry_changed = [this] {
        item_rect.set(effect_rect({*width, *height}));
    };
    width.value_changed() += geometry_changed;
    height.value_changed() += geometry_changed;
    auto_padding_enabled.value_changed() += geometry_changed;
    padding_rect.value_changed() += geometry_changed;
    blur_enabled.value_changed() += geometry_changed;
    shadow_enabled.value_changed() += geometry_changed;
    blur_max.value_changed() += geometry_changed;
    blur_multiplier.value_changed() += geometry_changed;
}

multi_effect::~multi_effect() = default;

void multi_effect::invalidate()
{
    if (impl_)
    {
        ++impl_->parameters;
    }
}

rect multi_effect::effect_rect(size target) const
{
    const float padding =
        auto_padding_enabled && (blur_enabled || shadow_enabled)
            ? std::max(0, *blur_max) *
                  (1.f + std::max(0.f, finite(*blur_multiplier)))
            : 0.f;
    const auto p = *padding_rect;
    return {-finite(p.x) - padding, -finite(p.y) - padding,
            target.width + finite(p.x) + finite(p.width) + padding * 2,
            target.height + finite(p.y) + finite(p.height) + padding * 2};
}

void multi_effect::draw(gfx::context ctx)
{
    item_ptr input = *source;
    if (!input)
    {
        has_proxy_source.set(false);
        return;
    }
    for (item* ancestor = this; ancestor; ancestor = ancestor->parent().get())
    {
        if (ancestor == input.get())
        {
            has_proxy_source.set(false);
            return;
        }
    }

    input->polish_tree();
    if (*width <= 0 || *height <= 0)
    {
        return;
    }
    const auto bounds = effect_rect({*width, *height});
    const bool padded = !(bounds == rect{0, 0, *width, *height});
    const auto area = detail::pixel_aligned(bounds, ctx.device_pixel_ratio);
    const auto capture_area =
        detail::scaled(area, *input->width / *width, *input->height / *height);
    const auto image = impl_->source.get(ctx, padded ? capture_area : rect{});
    has_proxy_source.set(impl_->source.active());
    render_effect(ctx, image, {*input->width, *input->height},
                  {*width, *height});
}

void multi_effect::render_effect(gfx::context ctx, const gfx::texture& input,
                                 size source_size, size target)
{
    if (impl_->rendering || !input || !ctx.canvas || source_size.width <= 0 ||
        source_size.height <= 0 || target.width <= 0 || target.height <= 0)
    {
        return;
    }
    struct guard
    {
        bool& flag;
        explicit guard(bool& flag) : flag(flag) { flag = true; }
        ~guard() { flag = false; }
    } rendering(impl_->rendering);

    const auto bounds = effect_rect(target);
    item_rect.set(bounds);
    const auto area = detail::pixel_aligned(bounds, ctx.device_pixel_ratio);
    const auto mask = mask_enabled ? impl_->mask.get(ctx) : gfx::texture{};
    if (mask_enabled && !mask)
    {
        return;
    }
    if (!impl_->output || !impl_->input_image.shares_storage_with(input) ||
        !impl_->mask_image.shares_storage_with(mask) ||
        !(impl_->input_bounds == input.bounds) ||
        !(impl_->source_size == source_size) || !(impl_->target == target) ||
        impl_->rendered_parameters != impl_->parameters ||
        impl_->pixel_ratio != ctx.device_pixel_ratio ||
        gfx::texture_access::device(impl_->output) != gfx::device_of(ctx))
    {
        auto surface = surface_for(area, ctx);
        if (!surface)
        {
            return;
        }
        const float sx = target.width / source_size.width;
        const float sy = target.height / source_size.height;
        const rect destination = detail::scaled(input.bounds, sx, sy);
        const float max_radius =
            std::max(0, *blur_max) *
            (1.f + std::max(0.f, finite(*blur_multiplier)));
        if (!std::isfinite(max_radius) || max_radius > 16384)
        {
            return;
        }
        // Gaussian support is approximately 3 sigma. Qt uses a blur pyramid,
        // so matching the radius contract does not imply pixel-identical
        // kernels.
        const float sigma = max_radius * amount(*blur) / 3.f;
        auto foreground = blur_enabled && sigma > 0
                              ? blurred(input, destination, area, sigma, ctx)
                              : input;
        const rect foreground_rect =
            blur_enabled && sigma > 0 ? area : destination;
        if (!foreground)
        {
            return;
        }

        auto shadow_shader = shader_for(input, destination);
        if (shadow_enabled)
        {
            const float s = std::max(0.f, finite(*shadow_scale, 1.f));
            // Blur before scaling, matching Qt's shadow texture coordinates.
            const auto shadow_image =
                blurred(input, destination, area,
                        max_radius * amount(*shadow_blur) / 3.f, ctx);
            const rect shadow_rect{
                target.width * .5f + (area.x - target.width * .5f) * s +
                    finite(*shadow_horizontal_offset),
                target.height * .5f + (area.y - target.height * .5f) * s +
                    finite(*shadow_vertical_offset),
                area.width * s, area.height * s};
            shadow_shader = shader_for(shadow_image, shadow_rect);
        }
        auto program = sk_ref_sp(composition());
        SkRuntimeShaderBuilder builder(program);
        builder.child("foreground") = shader_for(foreground, foreground_rect);
        builder.child("shadow") = shadow_shader;
        builder.child("maskImage") =
            mask ? shader_for(mask,
                              detail::stretched(mask, **mask_source, bounds))
                 : nullptr;
        builder.uniform("contrast") = std::clamp(finite(*contrast), -1.f, 1.f);
        builder.uniform("brightness") =
            std::clamp(finite(*brightness), -1.f, 1.f);
        builder.uniform("saturation") = std::max(-1.f, finite(*saturation));
        const auto tint = *colorization_color;
        builder.uniform("tint") =
            SkV4{tint.r / 255.f, tint.g / 255.f, tint.b / 255.f,
                 amount(*colorization) * tint.a / 255.f};
        const auto c = *shadow_color;
        const float alpha = amount(*shadow_opacity) * c.a / 255.f;
        builder.uniform("shadowTint") =
            SkV4{c.r / 255.f * alpha, c.g / 255.f * alpha, c.b / 255.f * alpha,
                 alpha};
        builder.uniform("shadowEnabled") =
            shadow_enabled && *shadow_scale > 0 ? 1.f : 0.f;
        builder.uniform("maskEnabled") = mask_enabled ? 1.f : 0.f;
        builder.uniform("inverted") = mask_inverted ? 1.f : 0.f;
        const float low = (amount(*mask_threshold_min) + .0001f) *
                          (1.f + amount(*mask_spread_at_min));
        const float high = (.9999f - amount(*mask_threshold_max)) *
                           (1.f + amount(*mask_spread_at_max));
        builder.uniform("thresholds") =
            SkV4{low - amount(*mask_spread_at_min) - .0001f, low,
                 high - amount(*mask_spread_at_max) - .0001f, high};
        SkPaint paint;
        paint.setShader(builder.makeShader());
        surface->getCanvas()->drawPaint(paint);
        impl_->output = gfx::texture_access::make(surface->makeImageSnapshot(),
                                                  area, gfx::device_of(ctx));
        impl_->input_image = input;
        impl_->mask_image = mask;
        impl_->input_bounds = input.bounds;
        impl_->source_size = source_size;
        impl_->target = target;
        impl_->pixel_ratio = ctx.device_pixel_ratio;
        impl_->rendered_parameters = impl_->parameters;
    }
    detail::draw_effect(ctx, impl_->output, area);
}
} // namespace circle
