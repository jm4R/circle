#include "sk_color_pixel.hpp"
#include <catch2/catch.hpp>
#include <circle/glow.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_glow.hpp>
#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

using namespace circle;

namespace {
sk_sp<SkSurface> render(item& root)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(100, 100));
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
} // namespace

TEST_CASE("glow preserves source and follows arbitrary source alpha")
{
    auto source = make_ptr<item>();
    source->width = source->height = 40;
    source->visible = false;
    auto disc = source->add<rectangle>();
    disc->x = disc->y = 10;
    disc->width = disc->height = 20;
    disc->radius = 10;
    disc->color = red;

    trackable<item> root;
    root->width = root->height = 100;
    auto effect = root->add<glow>();
    effect->x = effect->y = 30;
    effect->width = effect->height = 40;
    effect->source = source;
    effect->radius = 12;
    effect->spread = .5f;
    effect->color = green;

    auto result = render(*root);
    REQUIRE(pixel(result, 50, 50) == SK_ColorRED);
    const auto outside = pixel(result, 50, 35);
    REQUIRE(SkColorGetA(outside) > 0);
    REQUIRE(SkColorGetG(outside) > SkColorGetR(outside));
    REQUIRE(SkColorGetA(pixel(result, 31, 31)) == 0);

    effect->spread = 1;
    result = render(*root);
    REQUIRE(SkColorGetA(pixel(result, 50, 35)) >= SkColorGetA(outside));

    disc->visible = false;
    REQUIRE(SkColorGetA(pixel(render(*root), 50, 50)) == 0);
}

TEST_CASE("glow supports source lifetime cycles and transparent border")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20;
    source->color = white;
    trackable<glow> effect;
    effect->width = effect->height = 20;
    effect->source = source;
    effect->transparent_border = false;
    REQUIRE(SkColorGetA(pixel(render(*effect), 10, 10)) == 255);
    REQUIRE(SkColorGetA(pixel(render(*effect), 25, 10)) == 0);

    source = nullptr;
    REQUIRE(SkColorGetA(pixel(render(*effect), 10, 10)) == 0);
    effect->source = effect;
    REQUIRE(SkColorGetA(pixel(render(*effect), 10, 10)) == 0);
}

TEST_CASE("rectangular glow mirrors Qt defaults and corner binding")
{
    trackable<rectangular_glow> effect;
    REQUIRE(effect->color == white);
    REQUIRE(effect->glow_radius == 0);
    REQUIRE(effect->spread == 0);
    REQUIRE(effect->corner_radius == 0);
    REQUIRE(effect->cached == false);

    effect->glow_radius = 12;
    REQUIRE(effect->corner_radius == 12);
    effect->corner_radius = 4;
    effect->glow_radius = 20;
    REQUIRE(effect->corner_radius == 4);
}

TEST_CASE("rectangular glow renders outside its item without changing geometry")
{
    auto root = make_ptr<item>();
    root->width = root->height = 100;
    auto effect = root->add<rectangular_glow>();
    effect->x = effect->y = 30;
    effect->width = 40;
    effect->height = 30;
    effect->glow_radius = 12;
    effect->corner_radius = 18;
    effect->spread = .25f;
    effect->color = blue;

    const auto result = render(*root);
    REQUIRE(SkColorGetB(pixel(result, 50, 45)) > 200);
    REQUIRE(SkColorGetA(pixel(result, 50, 27)) > 0);
    REQUIRE(SkColorGetA(pixel(result, 5, 5)) == 0);
    REQUIRE(root->children_width == 70);
    REQUIRE(root->children_height == 60);
}
