#include "sk_color_pixel.hpp"
#include <catch2/catch.hpp>
#include <circle/conical_gradient.hpp>
#include <circle/drop_shadow.hpp>
#include <circle/opacity_mask.hpp>
#include <circle/radial_gradient.hpp>
#include <circle/rectangle.hpp>
#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

using namespace circle;

namespace {
sk_sp<SkSurface> render(item& root, int width = 100, int height = 100)
{
    auto surface =
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width, height));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    root.polish_tree();
    root.render(ctx);
    return surface;
}

SkColor pixel(const sk_sp<SkSurface>& surface, int x, int y)
{
    SkColor result{};
    REQUIRE(surface->readPixels(sk_color_pixel_info(), &result, sizeof(result),
                                x, y));
    return result;
}

bool nearly_red(SkColor color)
{
    return SkColorGetA(color) == 255 && SkColorGetR(color) > 245 &&
           SkColorGetB(color) < 10;
}

gradient red_to_blue()
{
    return gradient{orientation::vertical,
                    {gradient_stop{0.f, red}, gradient_stop{1.f, blue}}};
}
} // namespace

TEST_CASE("OpacityMask multiplies fractional alpha and can invert the mask")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 100;
    source->color = argb(0x80ff0000);
    auto mask = make_ptr<rectangle>();
    mask->width = mask->height = 100;
    mask->color = argb(0x40000000);
    trackable<opacity_mask> effect;
    effect->width = effect->height = 100;
    effect->source = source;
    effect->mask_source = mask;
    REQUIRE(SkColorGetA(pixel(render(*effect), 50, 50)) == 32);
    effect->invert = true;
    REQUIRE(SkColorGetA(pixel(render(*effect), 50, 50)) == 96);
    effect->cached = true;
    mask->color = white;
    REQUIRE(SkColorGetA(pixel(render(*effect), 50, 50)) == 0);
    effect->invert = false;
    REQUIRE(SkColorGetA(pixel(render(*effect), 50, 50)) == 128);
}

TEST_CASE("DropShadow offsets source alpha without moving the foreground")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20;
    source->color = white;
    trackable<drop_shadow> effect;
    effect->width = effect->height = 20;
    effect->source = source;
    effect->radius = 0;
    effect->color = red;
    effect->horizontal_offset = 25;
    const auto result = render(*effect);
    REQUIRE(pixel(result, 10, 10) == SK_ColorWHITE);
    REQUIRE(pixel(result, 35, 10) == SK_ColorRED);
    REQUIRE(pixel(result, 65, 10) == SK_ColorTRANSPARENT);
    effect->cached = true;
    effect->horizontal_offset = 50;
    const auto changed = render(*effect);
    REQUIRE(pixel(changed, 35, 10) == SK_ColorTRANSPARENT);
    REQUIRE(pixel(changed, 60, 10) == SK_ColorRED);
}

TEST_CASE("ConicalGradient rotates clockwise from the top and supports a mask")
{
    trackable<conical_gradient> effect;
    effect->width = effect->height = 100;
    effect->gradient = red_to_blue();
    const auto result = render(*effect);
    REQUIRE(SkColorGetR(pixel(result, 75, 50)) >
            SkColorGetR(pixel(result, 25, 50)));
    effect->angle = 90;
    const auto rotated = render(*effect);
    REQUIRE(SkColorGetR(pixel(rotated, 50, 75)) >
            SkColorGetR(pixel(rotated, 50, 25)));
    auto mask = make_ptr<rectangle>();
    mask->width = mask->height = 100;
    mask->radius = 50;
    mask->color = white;
    effect->source = mask;
    REQUIRE(SkColorGetA(pixel(render(*effect), 2, 2)) == 0);
    REQUIRE(SkColorGetA(pixel(render(*effect), 50, 50)) == 255);
}

TEST_CASE("radial gradient mirrors Qt defaults and radius bindings")
{
    trackable<radial_gradient> effect;
    REQUIRE(effect->horizontal_offset == 0);
    REQUIRE(effect->vertical_offset == 0);
    REQUIRE(effect->angle == 0.f);
    REQUIRE(effect->cached == false);
    REQUIRE(effect->gradient->stops() ==
            gradient::stops_t{gradient_stop{0.f, white},
                              gradient_stop{1.f, black}});

    effect->width = 80;
    effect->height = 30;
    REQUIRE(effect->horizontal_radius == 80);
    REQUIRE(effect->vertical_radius == 30);
    effect->horizontal_radius = 10;
    effect->width = 120;
    REQUIRE(effect->horizontal_radius == 10);
}

TEST_CASE("radial gradient reaches the last stop at its radius")
{
    trackable<radial_gradient> effect;
    effect->width = effect->height = 100;
    effect->gradient = red_to_blue();

    auto result = render(*effect);
    REQUIRE(nearly_red(pixel(result, 50, 50)));
    const auto halfway = pixel(result, 99, 50);
    REQUIRE(SkColorGetA(halfway) == 255);
    REQUIRE(SkColorGetR(halfway) > 100);
    REQUIRE(SkColorGetB(halfway) > 100);

    effect->horizontal_radius = 50;
    effect->vertical_radius = 50;
    result = render(*effect);
    REQUIRE(pixel(result, 0, 0) == SK_ColorBLUE);
    REQUIRE(SkColorGetB(pixel(result, 50, 25)) <
            SkColorGetB(pixel(result, 50, 5)));
}

TEST_CASE("radial gradient offset moves the center")
{
    trackable<radial_gradient> effect;
    effect->width = effect->height = 100;
    effect->horizontal_radius = effect->vertical_radius = 40;
    effect->horizontal_offset = 30;
    effect->vertical_offset = -20;
    effect->gradient = red_to_blue();

    const auto result = render(*effect);
    REQUIRE(nearly_red(pixel(result, 80, 30)));
    REQUIRE(pixel(result, 10, 90) == SK_ColorBLUE);
}

TEST_CASE("radial gradient angle rotates the ellipse clockwise")
{
    trackable<radial_gradient> effect;
    effect->width = effect->height = 100;
    effect->horizontal_radius = 50;
    effect->vertical_radius = 10;
    effect->gradient = red_to_blue();

    auto result = render(*effect);
    REQUIRE(SkColorGetR(pixel(result, 75, 50)) > 100);
    REQUIRE(pixel(result, 50, 80) == SK_ColorBLUE);

    effect->angle = 45;
    result = render(*effect);
    REQUIRE(SkColorGetR(pixel(result, 65, 65)) > 100);
    REQUIRE(pixel(result, 70, 30) == SK_ColorBLUE);
}

TEST_CASE("radial gradient source alpha masks the gradient")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 50;
    source->radius = 25;
    source->color = white;

    trackable<radial_gradient> effect;
    effect->width = effect->height = 100;
    effect->gradient = red_to_blue();
    effect->source = source;

    auto result = render(*effect);
    REQUIRE(nearly_red(pixel(result, 50, 50)));
    REQUIRE(SkColorGetA(pixel(result, 3, 3)) == 0);

    effect->opacity = .5f;
    const auto translucent = SkColorGetA(pixel(render(*effect), 50, 50));
    REQUIRE(translucent >= 127);
    REQUIRE(translucent <= 128);

    effect->opacity = 1.f;
    effect->source = effect;
    REQUIRE(SkColorGetA(pixel(render(*effect), 50, 50)) == 0);

    effect->source = source;
    source = nullptr;
    REQUIRE(SkColorGetA(pixel(render(*effect), 3, 3)) == 255);
}

TEST_CASE("ConicalGradient keeps opposite colors distinct on rotated axes")
{
    trackable<conical_gradient> effect;
    effect->width = 260;
    effect->height = 140;
    effect->angle = 45;
    effect->horizontal_offset = 24;
    effect->vertical_offset = -18;
    effect->gradient = gradient{orientation::vertical,
                                {{0, color{0x06b6d4}},
                                 {0.25f, color{0xa855f7}},
                                 {0.5f, color{0xf97316}},
                                 {0.75f, color{0xec4899}},
                                 {1, color{0x06b6d4}}}};
    const auto result = render(*effect, 260, 140);
    const auto require_color = [&](int x, int y, color expected) {
        const auto actual = pixel(result, x, y);
        REQUIRE(SkColorGetR(actual) == Approx(expected.r).margin(3));
        REQUIRE(SkColorGetG(actual) == Approx(expected.g).margin(3));
        REQUIRE(SkColorGetB(actual) == Approx(expected.b).margin(3));
    };
    require_color(238, 6, color{0x06b6d4});
    require_color(212, 20, color{0x06b6d4});
    require_color(199, 27, color{0x06b6d4});
    require_color(186, 34, color{0x06b6d4});
    require_color(173, 41, color{0x06b6d4});
    require_color(147, 55, color{0xf97316});
    require_color(134, 62, color{0xf97316});
    require_color(121, 69, color{0xf97316});
}
