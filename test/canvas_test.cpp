#include "sk_color_pixel.hpp"

#include <circle/canvas.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include "private/context_access.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkSurface.h>

#include <catch2/catch.hpp>

#include <cmath>
#include <functional>
#include <limits>
#include <numbers>

using namespace circle;

namespace {

constexpr color black_ink{0, 0, 0};
constexpr float pi = std::numbers::pi_v<float>;

struct fixture
{
    runtime host_runtime;
    scene view{host_runtime, 100, 100};
    tracking_ptr<canvas> board{view.content_item()->add<canvas>()};
    sk_sp<SkSurface> surface{
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(200, 200))};

    explicit fixture(std::function<void(context_2d&)> paint)
    {
        board->width = board->height = 100;
        board->paint += std::move(paint);
        render();
    }

    void render(float scale = 1)
    {
        auto* target = surface->getCanvas();
        target->clear(SK_ColorWHITE);
        target->save();
        target->scale(scale, scale);
        gfx::context ctx;
        ctx.canvas = target;
        gfx::runtime_of(ctx) = &host_runtime;
        board->render(ctx);
        target->restore();
    }

    // Rounding differs between builds of Skia.
    bool is(int x, int y, color expected)
    {
        const auto found = at(x, y);
        CAPTURE(x, y, int{found.r}, int{found.g}, int{found.b});
        CHECK(std::abs(found.r - expected.r) <= 2);
        CHECK(std::abs(found.g - expected.g) <= 2);
        CHECK(std::abs(found.b - expected.b) <= 2);
        return true;
    }

    color at(int x, int y)
    {
        SkColor pixel{};
        REQUIRE(surface->readPixels(sk_color_pixel_info(), &pixel,
                                    sizeof(pixel), x, y));
        return {static_cast<std::uint8_t>(SkColorGetR(pixel)),
                static_cast<std::uint8_t>(SkColorGetG(pixel)),
                static_cast<std::uint8_t>(SkColorGetB(pixel))};
    }

    int dark_pixels(int left, int top, int right, int bottom)
    {
        int result{};
        for (int y = top; y < bottom; ++y)
        {
            for (int x = left; x < right; ++x)
            {
                result += at(x, y).r < 128 ? 1 : 0;
            }
        }
        return result;
    }
};

} // namespace

TEST_CASE("canvas draws paths like QML Canvas")
{
    // Pixels measured with Qt Quick 6.10.
    fixture test{[](context_2d& ctx) {
        ctx.fill_style = red;
        ctx.fill_rect(0, 0, 20, 20);
        ctx.clear_rect(5, 5, 10, 10);

        ctx.begin_path();
        ctx.move_to(30, 0);
        ctx.line_to(50, 0);
        ctx.translate(10, 10);
        ctx.line_to(40, 10);
        ctx.close_path();
        ctx.fill_style = color{0, 0, 255};
        ctx.fill();
        ctx.reset_transform();

        ctx.fill_style = green;
        ctx.begin_path();
        ctx.arc(15, 45, 10, 0, pi);
        ctx.fill();
        ctx.begin_path();
        ctx.arc(45, 45, 10, 0, pi, true);
        ctx.fill();
        ctx.begin_path();
        ctx.arc(75, 45, 10, 0, 2 * pi);
        ctx.line_width = 4;
        ctx.stroke();
        ctx.begin_path();
        ctx.ellipse(0, 70, 20, 10);
        ctx.fill();

        ctx.save();
        ctx.begin_path();
        ctx.rect(30, 70, 10, 10);
        ctx.clip();
        ctx.fill_style = color{255, 0, 255};
        ctx.fill_rect(0, 60, 100, 40);
        ctx.restore();
        REQUIRE(std::get<color>(ctx.fill_style) == green);
        ctx.fill_style = color{128, 128, 128};
        ctx.fill_rect(60, 70, 10, 10);

        ctx.fill_style = canvas_gradient::linear(80, 0, 100, 0)
                             .add_color_stop(1, white)
                             .add_color_stop(0, black);
        ctx.fill_rect(80, 70, 20, 20);

        ctx.line_dash = {4, 2};
        ctx.begin_path();
        ctx.move_to(60, 95);
        ctx.line_to(80, 95);
        ctx.stroke_style = red;
        ctx.line_width = 2;
        ctx.stroke();
    }};
    const color blue{0, 0, 255};
    const color magenta{255, 0, 255};
    REQUIRE(test.is(2, 2, red));
    REQUIRE(test.is(10, 10, white));
    REQUIRE(test.is(45, 5, blue));
    REQUIRE(test.is(46, 15, blue));
    REQUIRE(test.is(49, 18, blue));
    REQUIRE(test.is(15, 50, green));
    REQUIRE(test.is(15, 40, white));
    REQUIRE(test.is(45, 40, green));
    REQUIRE(test.is(45, 50, white));
    REQUIRE(test.is(75, 35, black_ink));
    REQUIRE(test.is(75, 45, white));
    REQUIRE(test.is(85, 45, black_ink));
    REQUIRE(test.is(10, 75, green));
    REQUIRE(test.is(1, 71, white));
    REQUIRE(test.is(35, 75, magenta));
    REQUIRE(test.is(45, 75, white));
    REQUIRE(test.is(65, 75, color{128, 128, 128}));
    REQUIRE(std::abs(test.at(90, 80).r - 134) <= 2);
    REQUIRE(test.is(62, 95, red));
    REQUIRE(test.is(65, 95, red));
    REQUIRE(test.is(69, 95, white));
}

TEST_CASE("canvas repaints on request and after a change of size")
{
    int paints{};
    color ink = red;
    fixture test{[&](context_2d& ctx) {
        ++paints;
        ctx.fill_style = ink;
        ctx.fill_rect(0, 0, 1000, 1000);
    }};
    REQUIRE(paints == 1);
    REQUIRE(test.is(99, 99, red));
    REQUIRE(test.is(100, 99, white));
    ink = green;
    test.render();
    REQUIRE(paints == 1);
    REQUIRE(test.is(50, 50, red));
    test.board->request_paint();
    test.board->request_paint();
    test.render();
    REQUIRE(paints == 2);
    REQUIRE(test.is(50, 50, green));
    test.board->width = 50;
    test.render();
    REQUIRE(paints == 3);
    REQUIRE(test.is(49, 50, green));
    REQUIRE(test.is(50, 50, white));
    test.board->height = 0;
    test.render();
    REQUIRE(test.is(10, 0, white));
}

TEST_CASE("canvas draws text by alignment and baseline")
{
    fixture test{[](context_2d& ctx) {
        ctx.font.pixel_size = 20;
        REQUIRE(ctx.measure_text("HH") ==
                Approx(2 * ctx.measure_text("H")).margin(0.5));
        ctx.fill_text("HH", 0, 20);
        ctx.text_align = canvas_text_align::right;
        ctx.text_baseline = canvas_text_baseline::top;
        ctx.fill_text("HH", 100, 50);
        ctx.text_align = canvas_text_align::center;
        ctx.text_baseline = canvas_text_baseline::middle;
        ctx.fill_text("HH", 50, 90);
    }};
    REQUIRE(test.dark_pixels(0, 0, 40, 20) > 20);
    REQUIRE(test.dark_pixels(0, 20, 100, 50) == 0);
    REQUIRE(test.dark_pixels(60, 50, 100, 75) > 20);
    REQUIRE(test.dark_pixels(0, 50, 60, 75) == 0);
    REQUIRE(test.dark_pixels(30, 78, 70, 100) > 20);
}

TEST_CASE("canvas stays sharp when scaled and respects opacity")
{
    fixture test{[](context_2d& ctx) {
        ctx.fill_style = black;
        ctx.fill_rect(10, 10, 10, 10);
        ctx.fill_rect(15, 10, 10, 10);
    }};
    test.render(2);
    REQUIRE(test.is(19, 30, white));
    REQUIRE(test.is(20, 30, black_ink));
    REQUIRE(test.is(49, 39, black_ink));
    REQUIRE(test.is(50, 40, white));

    test.board->opacity = 0.5f;
    test.render();
    // The overlapping part is not darker.
    REQUIRE(std::abs(test.at(12, 15).r - 128) <= 2);
    REQUIRE(test.at(17, 15) == test.at(12, 15));
}

TEST_CASE("canvas ignores unusable values")
{
    fixture test{[](context_2d& ctx) {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        ctx.restore();
        ctx.close_path();
        ctx.fill();
        ctx.line_to(nan, 0);
        ctx.scale(0, 0);
        ctx.arc(10, 10, -5, 0, 1);
        ctx.stroke();
        ctx.fill_style = canvas_gradient::linear(0, 0, 0, 0);
        ctx.fill_rect(0, 0, 100, 100);
        ctx.save();
        ctx.fill_style = red;
        ctx.begin_path();
        ctx.rect(50, 50, 10, 10);
        REQUIRE(ctx.is_point_in_path(55, 55));
        REQUIRE_FALSE(ctx.is_point_in_path(65, 55));
        ctx.fill();
    }};
    REQUIRE(test.is(5, 5, white));
    REQUIRE(test.is(55, 55, red));
}
