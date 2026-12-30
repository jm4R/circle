#include "sk_color_pixel.hpp"
#include <catch2/catch.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/shader_effect.hpp>
#include <filesystem>
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

using namespace circle;

namespace {
SkColor render(shader_effect& value)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(40, 40));
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    value.render(ctx);
    SkColor result{};
    REQUIRE(surface->readPixels(sk_color_pixel_info(), &result, sizeof(result),
                                20, 20));
    return result;
}
} // namespace

TEST_CASE(
    "ShaderEffect compiles SkSL and binds scalar uniforms and item samplers")
{
    runtime host_runtime;
    trackable<shader_effect> value;
    value->width = value->height = 40;
    value->fragment_shader = (std::filesystem::path(__FILE__).parent_path() /
                              "data/shaders/source.sksl")
                                 .string();
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20;
    source->color = red;
    property<unit> factor{.5};
    value->bind_uniform("factor", factor);
    value->set_sampler("source", source);
    REQUIRE(SkColorGetA(render(*value)) == 128);
    REQUIRE(value->status == shader_effect::compiled);
    factor = 1;
    REQUIRE(render(*value) == SK_ColorRED);
    value->opacity = .5;
    REQUIRE(SkColorGetA(render(*value)) == 128);
    value->set_uniform("factor", 1.f);
    factor = 0;
    REQUIRE(SkColorGetA(render(*value)) == 128);
}

TEST_CASE("ShaderEffect reports file and uniform errors and recovers")
{
    trackable<shader_effect> value;
    value->width = value->height = 40;
    value->fragment_shader = "/nonexistent/circle-shader.sksl";
    render(*value);
    REQUIRE(value->status == shader_effect::error);
    REQUIRE_FALSE(value->log->empty());
    value->fragment_shader = (std::filesystem::path(__FILE__).parent_path() /
                              "data/shaders/source.sksl")
                                 .string();
    value->set_uniform("factor", std::vector<float>{1, 2});
    render(*value);
    REQUIRE(value->status == shader_effect::error);
    value->set_uniform("factor", 1.f);
    render(*value);
    REQUIRE(value->status == shader_effect::compiled);
}
