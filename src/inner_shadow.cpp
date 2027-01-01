#include "private/effect_source_proxy.hpp"
#include "private/render_device.hpp"
#include "private/source_layer.hpp"
#include "private/texture_backend.hpp"
#include <algorithm>
#include <circle/inner_shadow.hpp>
#include <cmath>
#include <include/core/SkBlendMode.h>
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
        uniform shader inverseMask;
        uniform float4 shadowColor;
        uniform float spread;
        half4 main(float2 p) {
            half4 c = foreground.eval(p);
            float edge = smoothstep(0.0, max(0.0001, 1.0 - spread),
                                    inverseMask.eval(p).a);
            float a = edge * shadowColor.a * c.a;
            c.rgb = shadowColor.rgb * edge * c.a + c.rgb * (1.0 - a);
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

struct inner_shadow_impl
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

inner_shadow::inner_shadow() : impl_(std::make_unique<inner_shadow_impl>())
{
    source.value_changed() += [this] {
        impl_->source.set_source(*source, [this] { redraw(); });
        invalidate();
        redraw();
    };
    redraw_on(color, radius, spread, horizontal_offset, vertical_offset);
}

inner_shadow::~inner_shadow() = default;

void inner_shadow::invalidate()
{
    if (impl_)
    {
        ++impl_->parameters;
    }
}

void inner_shadow::draw(gfx::context ctx)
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
        target.width <= 0 || target.height <= 0 ||
        !std::isfinite(ctx.device_pixel_ratio) || ctx.device_pixel_ratio <= 0)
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
    if (!input)
    {
        return;
    }
    const auto dpr = ctx.device_pixel_ratio;
    const rect output_area =
        detail::pixel_aligned({0, 0, target.width, target.height}, dpr);
    const float sx = target.width / source_size.width;
    const float sy = target.height / source_size.height;
    const rect destination{input.bounds.x * sx, input.bounds.y * sy,
                           input.bounds.width * sx, input.bounds.height * sy};

    if (!impl_->output || !impl_->input.shares_storage_with(input) ||
        !(impl_->input_bounds == input.bounds) ||
        !(impl_->source_size == source_size) || !(impl_->target == target) ||
        impl_->pixel_ratio != ctx.device_pixel_ratio ||
        impl_->rendered_parameters != impl_->parameters ||
        gfx::texture_access::device(impl_->output) != gfx::device_of(ctx))
    {
        const float blur_radius = std::clamp(finite(*radius), 0.f, 16384.f);
        const float offset_x =
            std::clamp(finite(*horizontal_offset), -16384.f, 16384.f);
        const float offset_y =
            std::clamp(finite(*vertical_offset), -16384.f, 16384.f);
        const float padding =
            blur_radius + std::max(std::abs(offset_x), std::abs(offset_y)) + 2;
        const rect mask_area = detail::pixel_aligned(
            {-padding, -padding, target.width + padding * 2,
             target.height + padding * 2},
            dpr);
        auto inverse_surface =
            gfx::make_surface(ctx, detail::pixel_count(mask_area.width, dpr),
                              detail::pixel_count(mask_area.height, dpr));
        auto output_surface =
            gfx::make_surface(ctx, detail::pixel_count(output_area.width, dpr),
                              detail::pixel_count(output_area.height, dpr));
        if (!inverse_surface || !output_surface)
        {
            return;
        }

        auto* inverse_canvas = inverse_surface->getCanvas();
        inverse_canvas->clear(SK_ColorWHITE);
        inverse_canvas->scale(dpr, dpr);
        inverse_canvas->translate(-mask_area.x, -mask_area.y);
        SkPaint cutout;
        cutout.setBlendMode(SkBlendMode::kDstOut);
        inverse_canvas->drawImageRect(
            gfx::texture_access::image(input),
            SkRect::MakeXYWH(destination.x, destination.y, destination.width,
                             destination.height),
            SkSamplingOptions(SkFilterMode::kLinear), &cutout);

        SkPaint blur;
        if (blur_radius > 0)
        {
            blur.setImageFilter(SkImageFilters::Blur(
                blur_radius / 3.f, blur_radius / 3.f, nullptr));
        }
        auto blurred_surface = gfx::make_surface(ctx, inverse_surface->width(),
                                                 inverse_surface->height());
        if (!blurred_surface)
        {
            return;
        }
        blurred_surface->getCanvas()->drawImage(
            inverse_surface->makeImageSnapshot(), 0, 0,
            SkSamplingOptions(SkFilterMode::kLinear), &blur);
        const auto inverse =
            gfx::texture_access::make(blurred_surface->makeImageSnapshot(),
                                      mask_area, gfx::device_of(ctx));

        auto* output_canvas = output_surface->getCanvas();
        output_canvas->clear(SK_ColorTRANSPARENT);
        output_canvas->scale(dpr, dpr);
        SkRuntimeShaderBuilder builder(sk_ref_sp(composition()));
        builder.child("foreground") = shader_for(input, destination);
        auto shifted = mask_area;
        shifted.x += offset_x;
        shifted.y += offset_y;
        builder.child("inverseMask") = shader_for(inverse, shifted);
        const auto c = *color;
        const float alpha = c.a / 255.f;
        builder.uniform("shadowColor") =
            SkV4{c.r / 255.f * alpha, c.g / 255.f * alpha, c.b / 255.f * alpha,
                 alpha};
        builder.uniform("spread") = std::clamp(finite(*spread), 0.f, 1.f);
        SkPaint paint;
        paint.setShader(builder.makeShader());
        output_canvas->drawPaint(paint);

        impl_->output =
            gfx::texture_access::make(output_surface->makeImageSnapshot(),
                                      output_area, gfx::device_of(ctx));
        impl_->input = input;
        impl_->input_bounds = input.bounds;
        impl_->source_size = source_size;
        impl_->target = target;
        impl_->pixel_ratio = dpr;
        impl_->rendered_parameters = impl_->parameters;
    }
    detail::draw_effect(ctx, impl_->output, output_area);
}

} // namespace circle
