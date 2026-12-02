#include <circle/rectangle.hpp>
#include <circle/rectangular_shadow.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

#include "sk_color_pixel.hpp"
#include <catch2/catch.hpp>

using namespace circle;

namespace {

SkColor render_shadow_pixel(item& root, int x, int y)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(100, 100));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorWHITE);

    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    root.render(ctx);

    SkColor pixel{};
    const auto info = sk_color_pixel_info();
    REQUIRE(surface->readPixels(info, &pixel, sizeof(pixel), x, y));
    return pixel;
}

} // namespace

TEST_CASE("rectangular_shadow has Qt RectangularShadow-like defaults")
{
    auto shadow = make_ptr<rectangular_shadow>();

    REQUIRE(shadow->color == color{0, 0, 0, 255});
    REQUIRE(shadow->blur == 0);
    REQUIRE(shadow->spread == 0);
    REQUIRE(shadow->radius == 0);
    REQUIRE(shadow->offset_x == 0);
    REQUIRE(shadow->offset_y == 0);
    REQUIRE(shadow->cached == false);
    REQUIRE(shadow->antialiasing == true);
}

TEST_CASE("rectangular_shadow draws only the shadow shape")
{
    auto root = make_ptr<item>();
    root->width = 100;
    root->height = 100;

    auto shadow = make_ptr<rectangular_shadow>();
    root->add(shadow);
    shadow->width = 20;
    shadow->height = 20;
    shadow->offset_x = 5;
    shadow->offset_y = 6;
    shadow->color = color{0, 0, 0, 255};

    const SkColor inside = render_shadow_pixel(*root, 6, 7);
    const SkColor outside = render_shadow_pixel(*root, 1, 1);

    REQUIRE(SkColorGetR(inside) < 10);
    REQUIRE(SkColorGetG(inside) < 10);
    REQUIRE(SkColorGetB(inside) < 10);
    REQUIRE(SkColorGetR(outside) == 255);
    REQUIRE(SkColorGetG(outside) == 255);
    REQUIRE(SkColorGetB(outside) == 255);
}

TEST_CASE("rectangular_shadow does not affect parent geometry or hit testing")
{
    auto root = make_ptr<item>();
    root->width = 100;
    root->height = 100;

    auto shadow = make_ptr<rectangular_shadow>();
    root->add(shadow);
    shadow->x = 10;
    shadow->y = 10;
    shadow->width = 20;
    shadow->height = 20;
    shadow->blur = 20;
    shadow->spread = 15;
    shadow->offset_x = 8;
    shadow->offset_y = 9;

    REQUIRE(root->children_width == 30);
    REQUIRE(root->children_height == 30);
    REQUIRE(root->find_mouse_target(20, 20) == nullptr);
    REQUIRE(root->find_mouse_target(40, 40) == nullptr);
}

TEST_CASE("rectangular_shadow can follow a rectangle with anchors and bindings")
{
    auto root = make_ptr<item>();
    root->width = 100;
    root->height = 100;

    auto panel = make_ptr<rectangle>();
    root->add(panel);
    panel->x = 10;
    panel->y = 12;
    panel->width = 40;
    panel->height = 30;
    panel->radius = 7;

    auto shadow = make_ptr<rectangular_shadow>();
    root->add(shadow);
    shadow->anchors.fill(panel);
    shadow->radius = BIND_EQ(panel->radius);

    root->polish_tree();

    REQUIRE(shadow->x == panel->x);
    REQUIRE(shadow->y == panel->y);
    REQUIRE(shadow->width == panel->width);
    REQUIRE(shadow->height == panel->height);
    REQUIRE(shadow->radius == 7);

    panel->radius = 11;
    REQUIRE(shadow->radius == 11);
}
