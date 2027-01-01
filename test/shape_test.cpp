#include "sk_color_pixel.hpp"

#include <circle/path_angle_arc.hpp>
#include <circle/path_line.hpp>
#include <circle/shape.hpp>
#include <circle/shape_path.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

#include <catch2/catch.hpp>

#include <limits>

using namespace circle;

namespace {

SkColor render_pixel(shape& value, int x, int y)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(120, 120));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorWHITE);

    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    value.render(ctx);

    SkColor pixel{};
    const auto info = sk_color_pixel_info();
    REQUIRE(surface->readPixels(info, &pixel, sizeof(pixel), x, y));
    return pixel;
}

bool is_dark(SkColor value)
{
    return SkColorGetR(value) < 40 && SkColorGetG(value) < 40 &&
           SkColorGetB(value) < 40;
}
std::vector<shape_path> line_paths(unit end_x)
{
    shape_path path{10, 10};
    path.fill_color = argb(0);
    path.stroke_color = black;
    path.add(path_line{end_x, 20});
    return {path};
}

} // namespace

TEST_CASE("shape_path has Qt-like stroke and fill defaults")
{
    shape_path path;

    REQUIRE(path.fill_color == white);
    REQUIRE(path.fill_gradient.stops().empty());
    REQUIRE(path.fill_gradient.orientation() == orientation::vertical);
    REQUIRE(path.stroke_color == white);
    REQUIRE(path.stroke_width == 1);
    REQUIRE(path.fill_rule == shape_path::odd_even_fill);
    REQUIRE(path.cap_style == shape_path::square_cap);
    REQUIRE(path.join_style == shape_path::bevel_join);
    REQUIRE(path.miter_limit == 2);
    REQUIRE(path.stroke_style == shape_path::solid_line);
    REQUIRE(path.dash_offset == 0);
    REQUIRE(path.dash_pattern == std::vector<unit>{4, 2});
}

TEST_CASE("shape_path preserves path element order and value semantics")
{
    shape_path path{10, 20};
    path.add(path_line{30, 40});
    path.add(path_angle_arc{50, 50, 10, 20, 0, 180, false});

    REQUIRE(path.elements().size() == 2);
    REQUIRE(std::holds_alternative<path_line>(path.elements()[0]));
    REQUIRE(std::holds_alternative<path_angle_arc>(path.elements()[1]));

    auto copy = path;
    REQUIRE(copy == path);
    copy.start_x = 11;
    REQUIRE_FALSE(copy == path);
}

TEST_CASE(
    "path_line relative coordinates override absolute coordinates per axis")
{
    shape_path path{10, 10};
    path.fill_color = argb(0);
    path.stroke_color = black;
    path.add(path_line{90, 90, 20, std::nullopt});

    trackable<shape> value;
    value->paths = std::vector{path};

    const auto bounds = value->bounding_rect();
    REQUIRE(bounds.x == Approx(10));
    REQUIRE(bounds.y == Approx(10));
    REQUIRE(bounds.width == Approx(20));
    REQUIRE(bounds.height == Approx(80));
}

TEST_CASE("shape renders path fill and stroke")
{
    shape_path path{10, 10};
    path.fill_color = green;
    path.stroke_color = red;
    path.stroke_width = 4;
    path.add(path_line{100, 10}).add(path_line{55, 100}).add(path_line{10, 10});

    trackable<shape> value;
    value->paths = std::vector{path};

    const auto inside = render_pixel(*value, 55, 45);
    REQUIRE(SkColorGetG(inside) > 200);
    REQUIRE(SkColorGetR(inside) < 40);

    const auto edge = render_pixel(*value, 55, 10);
    REQUIRE(SkColorGetR(edge) > 200);
    REQUIRE(SkColorGetG(edge) < 40);
}

TEST_CASE("shape fill gradient follows path bounds and overrides fill color")
{
    shape_path path{10, 10};
    path.fill_color = green;
    path.fill_gradient =
        gradient{orientation::horizontal, {{0, red}, {1, blue}}};
    path.stroke_color = argb(0);
    path.add(path_line{110, 10})
        .add(path_line{110, 110})
        .add(path_line{10, 110})
        .add(path_line{10, 10});

    trackable<shape> value;
    value->paths = std::vector{path};

    const auto left = render_pixel(*value, 20, 60);
    REQUIRE(SkColorGetR(left) > 200);
    REQUIRE(SkColorGetG(left) < 40);
    REQUIRE(SkColorGetB(left) < 60);

    const auto right = render_pixel(*value, 100, 60);
    REQUIRE(SkColorGetR(right) < 60);
    REQUIRE(SkColorGetG(right) < 40);
    REQUIRE(SkColorGetB(right) > 200);

    path.fill_gradient = gradient{orientation::vertical, {{0, red}, {1, blue}}};
    value->paths = std::vector{path};

    const auto top = render_pixel(*value, 60, 20);
    REQUIRE(SkColorGetR(top) > 200);
    REQUIRE(SkColorGetB(top) < 60);

    const auto bottom = render_pixel(*value, 60, 100);
    REQUIRE(SkColorGetR(bottom) < 60);
    REQUIRE(SkColorGetB(bottom) > 200);
}

TEST_CASE("path_angle_arc renders a full clockwise circle")
{
    shape_path path;
    path.fill_color = argb(0);
    path.stroke_color = black;
    path.stroke_width = 3;
    path.add(path_angle_arc{50, 50, 20, 20, 0, 360, true});

    trackable<shape> value;
    value->paths = std::vector{path};

    const auto bounds = value->bounding_rect();
    REQUIRE(bounds.x == Approx(30));
    REQUIRE(bounds.y == Approx(30));
    REQUIRE(bounds.width == Approx(40));
    REQUIRE(bounds.height == Approx(40));
    REQUIRE(is_dark(render_pixel(*value, 70, 50)));
    REQUIRE(is_dark(render_pixel(*value, 50, 70)));
    REQUIRE(is_dark(render_pixel(*value, 30, 50)));
    REQUIRE(is_dark(render_pixel(*value, 50, 30)));
}

TEST_CASE("path_angle_arc clamps huge sweeps and ignores non-finite arcs")
{
    auto ring = [](unit sweep) {
        shape_path path;
        path.fill_color = argb(0);
        path.stroke_color = black;
        path.stroke_width = 3;
        path.add(path_angle_arc{50, 50, 20, 20, 0, sweep, true});
        return path;
    };

    trackable<shape> clamped;
    clamped->paths = std::vector{ring(1e30f)};
    REQUIRE(clamped->bounding_rect().width == Approx(40));
    REQUIRE(is_dark(render_pixel(*clamped, 50, 30)));
    REQUIRE(is_dark(render_pixel(*clamped, 30, 50)));

    trackable<shape> ignored;
    ignored->paths = std::vector{ring(std::numeric_limits<unit>::infinity()),
                                 ring(std::numeric_limits<unit>::quiet_NaN())};
    REQUIRE(ignored->bounding_rect().width == 0);
    REQUIRE_FALSE(is_dark(render_pixel(*ignored, 70, 50)));
}

TEST_CASE("zero-length paths stroke nothing like Qt Quick Shapes")
{
    auto cap = GENERATE(shape_path::square_cap, shape_path::round_cap);
    shape_path dot{50, 50, {path_line{50, 50}}};
    dot.fill_color = argb(0);
    dot.stroke_color = black;
    dot.stroke_width = 10;
    dot.cap_style = cap;
    shape_path zero_radius;
    zero_radius.fill_color = argb(0);
    zero_radius.stroke_color = black;
    zero_radius.stroke_width = 10;
    zero_radius.cap_style = cap;
    zero_radius.add(path_angle_arc{80, 80, 0, 0, 0, 360});

    trackable<shape> value;
    value->paths = std::vector{dot, zero_radius};
    REQUIRE_FALSE(is_dark(render_pixel(*value, 50, 50)));
    REQUIRE_FALSE(is_dark(render_pixel(*value, 80, 80)));
}

TEST_CASE(
    "path_angle_arc move_to_start controls connection to previous element")
{
    shape_path connected{10, 50};
    connected.fill_color = argb(0);
    connected.stroke_color = black;
    connected.stroke_width = 3;
    connected.add(path_angle_arc{50, 50, 20, 20, 0, 90, false});

    trackable<shape> with_connection;
    with_connection->paths = std::vector{connected};
    REQUIRE(is_dark(render_pixel(*with_connection, 40, 50)));

    shape_path separate{10, 50};
    separate.fill_color = argb(0);
    separate.stroke_color = black;
    separate.stroke_width = 3;
    separate.add(path_angle_arc{50, 50, 20, 20, 0, 90, true});

    trackable<shape> without_connection;
    without_connection->paths = std::vector{separate};
    REQUIRE_FALSE(is_dark(render_pixel(*without_connection, 40, 50)));
}

TEST_CASE("replacing shape paths updates bounds and rendered content")
{
    shape_path first{10, 10};
    first.fill_color = argb(0);
    first.stroke_color = black;
    first.stroke_width = 2;
    first.add(path_line{30, 30});

    trackable<shape> value;
    value->paths = std::vector{first};
    REQUIRE(value->implicit_width == Approx(30));
    REQUIRE(value->implicit_height == Approx(30));

    shape_path second{40, 40};
    second.fill_color = argb(0);
    second.stroke_color = black;
    second.stroke_width = 2;
    second.add(path_line{90, 80});
    value->paths = std::vector{second};

    REQUIRE(value->implicit_width == Approx(90));
    REQUIRE(value->implicit_height == Approx(80));
    REQUIRE_FALSE(is_dark(render_pixel(*value, 20, 20)));
    REQUIRE(is_dark(render_pixel(*value, 65, 60)));
}

TEST_CASE("shape_path fill rule distinguishes overlapping windings")
{
    auto twice_around = [](shape_path::fill_rule_t rule) {
        shape_path path{10, 10};
        path.fill_color = green;
        path.stroke_color = argb(0);
        path.fill_rule = rule;
        for (int i = 0; i != 2; ++i)
        {
            path.add(path_line{90, 10})
                .add(path_line{90, 90})
                .add(path_line{10, 90})
                .add(path_line{10, 10});
        }
        return path;
    };

    trackable<shape> odd_even;
    odd_even->paths = std::vector{twice_around(shape_path::odd_even_fill)};
    REQUIRE(SkColorGetG(render_pixel(*odd_even, 50, 50)) == 255);

    trackable<shape> winding;
    winding->paths = std::vector{twice_around(shape_path::winding_fill)};
    REQUIRE(SkColorGetG(render_pixel(*winding, 50, 50)) > 200);
    REQUIRE(SkColorGetR(render_pixel(*winding, 50, 50)) < 40);
}

TEST_CASE("shape supports Qt-style stroke caps and dash units")
{
    shape_path dashed{10, 20};
    dashed.fill_color = argb(0);
    dashed.stroke_color = black;
    dashed.stroke_width = 4;
    dashed.cap_style = shape_path::flat_cap;
    dashed.stroke_style = shape_path::dash_line;
    dashed.dash_pattern = {2, 2};
    dashed.add(path_line{110, 20});

    trackable<shape> value;
    value->paths = std::vector{dashed};

    REQUIRE(is_dark(render_pixel(*value, 14, 20)));
    REQUIRE_FALSE(is_dark(render_pixel(*value, 22, 20)));
    REQUIRE(is_dark(render_pixel(*value, 30, 20)));
}

TEST_CASE("shape paths can be bound as one reactive value")
{
    property<unit> end_x{30};
    trackable<shape> value;
    value->paths = BIND((end_x, x), line_paths(x));

    REQUIRE(value->bounding_rect().width == Approx(20));
    end_x = 70;
    REQUIRE(value->bounding_rect().width == Approx(60));
    REQUIRE(value->implicit_width == Approx(70));
}

TEST_CASE("shape opacity is applied to fill and stroke")
{
    shape_path path{10, 10};
    path.fill_color = black;
    path.stroke_color = argb(0);
    path.add(path_line{90, 10})
        .add(path_line{90, 90})
        .add(path_line{10, 90})
        .add(path_line{10, 10});

    trackable<shape> value;
    value->opacity = 0.5f;
    value->paths = std::vector{path};

    const auto pixel = render_pixel(*value, 50, 50);
    REQUIRE(SkColorGetR(pixel) == Approx(127).margin(1));
    REQUIRE(SkColorGetG(pixel) == Approx(127).margin(1));
    REQUIRE(SkColorGetB(pixel) == Approx(127).margin(1));
}
