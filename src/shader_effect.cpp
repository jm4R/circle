#include "private/effect_source_proxy.hpp"
#include "private/gfx.hpp"
#include "private/source_layer.hpp"
#include "private/texture_backend.hpp"
#include <circle/shader_effect.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkData.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkShader.h>
#include <include/effects/SkRuntimeEffect.h>
#include <map>

namespace circle {
struct shader_effect_impl
{
    struct binding
    {
        scoped_connection changed, destroyed;
    };
    struct sampler
    {
        item_ptr source;
        detail::effect_source_proxy proxy;
    };
    sk_sp<SkRuntimeEffect> program;
    std::map<std::string, std::vector<float>> uniforms;
    std::map<std::string, binding> bindings;
    std::map<std::string, sampler> samplers;
    bool dirty{true};
    bool rendering{};
};

shader_effect::shader_effect() : impl_{std::make_unique<shader_effect_impl>()}
{
    fragment_shader.value_changed() += [this] {
        impl_->dirty = true;
        impl_->program = nullptr;
        status.set(uncompiled);
        log.set(std::string{});
        set_polish_needed();
    };
    redraw_on(blending);
}

shader_effect::~shader_effect() = default;

void shader_effect::set_uniform(std::string name, std::vector<float> values)
{
    impl_->bindings.erase(name);
    impl_->uniforms[std::move(name)] = std::move(values);
    redraw();
}

void shader_effect::set_uniform(std::string name, unit value)
{
    set_uniform(std::move(name), std::vector<float>{value});
}

void shader_effect::set_uniform(std::string name, color value)
{
    const float alpha = value.a / 255.f;
    set_uniform(std::move(name),
                std::vector<float>{value.r / 255.f * alpha,
                                   value.g / 255.f * alpha,
                                   value.b / 255.f * alpha, alpha});
}

void shader_effect::bind_uniform(std::string name, const property<unit>& value)
{
    bind_uniform(std::move(name), property_view<unit>{value});
}

void shader_effect::bind_uniform(std::string name, property_view<unit> value)
{
    set_uniform(name, *value);
    auto& binding = impl_->bindings[name];
    binding.changed = value.value_changed().connect(
        [this, name](const property_view<unit>& value) {
            impl_->uniforms[name] = {*value};
            redraw();
        });
    binding.destroyed = value.before_destroyed().connect(
        [this, name] { impl_->bindings.erase(name); });
}

void shader_effect::set_sampler(std::string name, item_ptr source)
{
    auto& sampler = impl_->samplers[std::move(name)];
    sampler.source = source;
    sampler.proxy.set_source(std::move(source), [this] { redraw(); });
    redraw();
}

void shader_effect::polish()
{
    compile();
}

void shader_effect::compile()
{
    if (!impl_->dirty)
    {
        return;
    }
    impl_->dirty = false;
    std::string source = "uniform shader source; half4 main(float2 p) { return "
                         "source.eval(p); }";
    if (!fragment_shader->empty())
    {
        auto path = *fragment_shader;
        if (path.rfind("file://", 0) == 0)
        {
            path.erase(0, 7);
        }
        const auto data = SkData::MakeFromFileName(path.c_str());
        if (!data || data->size() > 4 * 1024 * 1024)
        {
            log.set(
                "Cannot read fragment shader (maximum source size is 4 MiB)");
            status.set(error);
            return;
        }
        source.assign(static_cast<const char*>(data->data()), data->size());
    }
    const auto result = SkRuntimeEffect::MakeForShader(SkString(source));
    impl_->program = result.effect;
    log.set(std::string{result.errorText.c_str()});
    status.set(impl_->program ? compiled : error);
}

void shader_effect::draw(gfx::context ctx)
{
    if (!ctx.canvas || *width <= 0 || *height <= 0 || impl_->rendering)
    {
        return;
    }
    compile();
    const auto program = impl_->program;
    if (!program)
    {
        return;
    }
    struct guard
    {
        bool& active;
        guard(bool& value) : active(value) { active = true; }
        ~guard() { active = false; }
    } rendering{impl_->rendering};
    SkRuntimeShaderBuilder builder(program);
    for (const auto& [name, values] : impl_->uniforms)
    {
        const auto* uniform = program->findUniform(name);
        if (!uniform ||
            uniform->sizeInBytes() != values.size() * sizeof(float) ||
            uniform->type >= SkRuntimeEffect::Uniform::Type::kInt)
        {
            log.set("Uniform type or size mismatch: " + name);
            status.set(error);
            return;
        }
        builder.uniform(name).set(values.data(),
                                  static_cast<int>(values.size()));
    }
    const auto* opacity_uniform = program->findUniform("qt_Opacity");
    if (opacity_uniform && opacity_uniform->sizeInBytes() == sizeof(float))
    {
        builder.uniform("qt_Opacity") = gfx::clamp_opacity(ctx.opacity);
    }
    const auto* size_uniform = program->findUniform("qt_Size");
    if (size_uniform && size_uniform->sizeInBytes() == sizeof(float) * 2)
    {
        const float size[]{*width, *height};
        builder.uniform("qt_Size").set(size, 2);
    }
    for (const auto& child : program->children())
    {
        if (child.type != SkRuntimeEffect::ChildType::kShader)
        {
            log.set("ShaderEffect supports shader children only");
            status.set(error);
            return;
        }
        auto input = SkShaders::Color(SK_ColorTRANSPARENT);
        const auto found = impl_->samplers.find(std::string{child.name});
        if (found != impl_->samplers.end())
        {
            bool cycle = false;
            for (item* ancestor = this; ancestor;
                 ancestor = ancestor->parent().get())
            {
                cycle |= ancestor == found->second.source.get();
            }
            const auto texture =
                cycle ? gfx::texture{} : found->second.proxy.get(ctx);
            if (texture)
            {
                const item& source = *found->second.source;
                const rect area =
                    detail::stretched(texture, source, {0, 0, *width, *height});
                auto matrix = SkMatrix::RectToRect(
                    SkRect::MakeWH(texture.width(), texture.height()),
                    SkRect::MakeXYWH(area.x, area.y, area.width, area.height));
                input = gfx::texture_access::image(texture)->makeShader(
                    SkTileMode::kDecal, SkTileMode::kDecal,
                    SkSamplingOptions(SkFilterMode::kLinear), matrix);
            }
        }
        builder.child(child.name) = std::move(input);
    }
    auto shader = builder.makeShader();
    if (!shader)
    {
        log.set("Cannot instantiate fragment shader");
        status.set(error);
        return;
    }
    log.set(std::string{});
    status.set(compiled);
    SkPaint paint;
    paint.setShader(std::move(shader));
    if (!opacity_uniform)
    {
        paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    }
    paint.setBlendMode(*blending ? SkBlendMode::kSrcOver : SkBlendMode::kSrc);
    ctx.canvas->drawRect(SkRect::MakeWH(*width, *height), paint);
}
} // namespace circle
