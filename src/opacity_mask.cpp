#include "private/effect_source_proxy.hpp"
#include "private/gfx.hpp"
#include "private/source_layer.hpp"
#include "private/texture_backend.hpp"
#include <circle/opacity_mask.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkShader.h>
#include <include/effects/SkRuntimeEffect.h>

namespace circle {
namespace {
sk_sp<SkShader> input_shader(const gfx::texture& texture,
                             const item_ptr& source, size target)
{
    if (!texture)
    {
        return SkShaders::Color(SK_ColorTRANSPARENT);
    }
    const rect area = detail::stretched(texture, *source,
                                        {0, 0, target.width, target.height});
    auto matrix = SkMatrix::RectToRect(
        SkRect::MakeWH(texture.width(), texture.height()),
        SkRect::MakeXYWH(area.x, area.y, area.width, area.height));
    return gfx::texture_access::image(texture)->makeShader(
        SkTileMode::kDecal, SkTileMode::kDecal,
        SkSamplingOptions(SkFilterMode::kLinear), matrix);
}
} // namespace

struct opacity_mask_impl
{
    detail::effect_source_proxy source;
    detail::effect_source_proxy mask;
    bool rendering{};
};

opacity_mask::opacity_mask() : impl_{std::make_unique<opacity_mask_impl>()}
{
    source.value_changed() += [this] {
        impl_->source.set_source(*source, [this] { redraw(); });
        redraw();
    };
    mask_source.value_changed() += [this] {
        impl_->mask.set_source(*mask_source, [this] { redraw(); });
        redraw();
    };
    cached.value_changed() += [this] { layer.enabled = *cached; };
    redraw_on(invert, cached);
}

opacity_mask::~opacity_mask() = default;

void opacity_mask::draw(gfx::context ctx)
{
    if (!ctx.canvas || *width <= 0 || *height <= 0 || impl_->rendering ||
        !*source)
    {
        return;
    }
    for (item* ancestor = this; ancestor; ancestor = ancestor->parent().get())
    {
        if (ancestor == source->get() || ancestor == mask_source->get())
        {
            return;
        }
    }
    struct guard
    {
        bool& flag;
        guard(bool& flag) : flag(flag) { flag = true; }
        ~guard() { flag = false; }
    } rendering{impl_->rendering};
    const auto input = impl_->source.get(ctx);
    if (!input)
    {
        return;
    }
    const auto mask = impl_->mask.get(ctx);
    static const auto effect = SkRuntimeEffect::MakeForShader(SkString(R"(
        uniform shader source;
        uniform shader mask;
        uniform float invert;
        half4 main(float2 p) {
            half a = mask.eval(p).a;
            return source.eval(p) * half(mix(a, 1 - a, invert));
        }
    )"));
    if (!effect.effect)
    {
        return;
    }
    SkRuntimeShaderBuilder builder(effect.effect);
    const size target{*width, *height};
    builder.child("source") = input_shader(input, *source, target);
    builder.child("mask") = input_shader(mask, *mask_source, target);
    builder.uniform("invert") = *invert ? 1.f : 0.f;
    SkPaint paint;
    paint.setShader(builder.makeShader());
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    const rect area =
        detail::pixel_aligned({0, 0, *width, *height}, ctx.device_pixel_ratio);
    SkAutoCanvasRestore restore(ctx.canvas, true);
    detail::snap_origin_to_pixel(*ctx.canvas, ctx.device_pixel_ratio);
    ctx.canvas->drawRect(SkRect::MakeWH(area.width, area.height), paint);
}
} // namespace circle
