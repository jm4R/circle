#include "sk_color_pixel.hpp"
#include <array>
#include <catch2/catch.hpp>
#include <chrono>
#include <circle/border_image.hpp>
#include <circle/diagnostics.hpp>
#include <circle/image.hpp>
#include <filesystem>
#include <fstream>
#include <include/core/SkCanvas.h>
#include <include/core/SkColor.h>
#include <include/core/SkData.h>
#include <include/core/SkImageInfo.h>
#include <include/core/SkPaint.h>
#include <include/core/SkStream.h>
#include <include/core/SkSurface.h>
#include <include/encode/SkPngEncoder.h>
#include <utility>
#include <vector>

using namespace circle;

namespace {

std::filesystem::path temp_png_path(const char* tag)
{
    return std::filesystem::temp_directory_path() /
           (std::string("circle-border-image-") + tag + "-" +
            std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()) +
            ".png");
}

struct temp_file
{
    std::filesystem::path path;

    explicit temp_file(std::filesystem::path value) : path{std::move(value)} {}
    temp_file(const temp_file&) = delete;
    temp_file& operator=(const temp_file&) = delete;
    temp_file(temp_file&& other) noexcept : path{std::exchange(other.path, {})}
    {
    }

    ~temp_file()
    {
        if (path.empty())
        {
            return;
        }
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
};

template <typename Paint>
temp_file write_png(const char* tag, int w, int h, Paint paint)
{
    temp_file file{temp_png_path(tag)};
    const auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
    REQUIRE(surface);
    paint(*surface->getCanvas());
    const auto encoded =
        SkPngEncoder::Encode(nullptr, surface->makeImageSnapshot().get(), {});
    REQUIRE(encoded);
    SkFILEWStream stream(file.path.string().c_str());
    REQUIRE(stream.write(encoded->data(), encoded->size()));
    return file;
}

void fill(SkCanvas& c, int x, int y, int w, int h, SkColor color)
{
    SkPaint p;
    p.setColor(color);
    c.drawRect(SkRect::MakeXYWH(x, y, w, h), p);
}

sk_sp<SkSurface> render(item& root, int w, int h)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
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

class diagnostic_capture
{
public:
    diagnostic_capture()
        : previous_{set_diagnostic_handler(
              [this](const diagnostic& value) { messages.push_back(value); })}
    {
    }
    ~diagnostic_capture() { set_diagnostic_handler(std::move(previous_)); }

    std::vector<diagnostic> messages;

private:
    diagnostic_handler previous_;
};

} // namespace

TEST_CASE("Image fill modes preserve aspect and react to geometry")
{
    const auto file = write_png("image-fit", 20, 10,
                                [](SkCanvas& c) { c.clear(SK_ColorRED); });
    trackable<image> img;
    REQUIRE(*img->smooth);
    img->source = file.path.string();
    img->width = img->height = 100;
    img->fill_mode = image::preserve_aspect_fit;
    auto result = render(*img, 100, 100);
    REQUIRE(*img->painted_width == Approx(100));
    REQUIRE(*img->painted_height == Approx(50));
    REQUIRE(pixel(result, 50, 5) == SK_ColorTRANSPARENT);
    REQUIRE(pixel(result, 50, 50) == SK_ColorRED);
    img->vertical_alignment = image::align_top;
    REQUIRE(pixel(render(*img, 100, 100), 50, 5) == SK_ColorRED);
    img->fill_mode = image::preserve_aspect_crop;
    REQUIRE(*img->painted_width == Approx(200));
    REQUIRE(*img->painted_height == Approx(100));
    img->width = 40;
    REQUIRE(*img->painted_width == Approx(200));
    img->fill_mode = image::pad;
    REQUIRE(*img->painted_width == Approx(20));
    REQUIRE(*img->painted_height == Approx(10));
    img->fill_mode = image::tile;
    REQUIRE(pixel(render(*img, 100, 100), 30, 90) == SK_ColorRED);
}

TEST_CASE("Image smooth selects linear filtering")
{
    const auto file = write_png("image-smooth", 2, 1, [](SkCanvas& c) {
        fill(c, 0, 0, 1, 1, SK_ColorBLACK);
        fill(c, 1, 0, 1, 1, SK_ColorWHITE);
    });

    trackable<image> img;
    img->source = file.path.string();
    img->width = 4;
    img->height = 1;

    const auto smooth_pixel = pixel(render(*img, 4, 1), 1, 0);
    REQUIRE(SkColorGetR(smooth_pixel) > 0);
    REQUIRE(SkColorGetR(smooth_pixel) < 255);

    img->smooth = false;
    REQUIRE(pixel(render(*img, 4, 1), 1, 0) == SK_ColorBLACK);
}

TEST_CASE("border_image has QML BorderImage-like defaults")
{
    auto img = make_ptr<border_image>();

    REQUIRE(img->source.get().empty());
    REQUIRE(*img->border_left == 0);
    REQUIRE(*img->border_top == 0);
    REQUIRE(*img->border_right == 0);
    REQUIRE(*img->border_bottom == 0);
    REQUIRE(*img->horizontal_tile_mode == border_image::tile_mode_t::stretch);
    REQUIRE(*img->vertical_tile_mode == border_image::tile_mode_t::stretch);
    REQUIRE(*img->smooth);
}

TEST_CASE("border_image publishes natural size after loading")
{
    const auto file =
        write_png("size", 12, 9, [](SkCanvas& c) { c.clear(SK_ColorRED); });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();

    render(*img, 12, 9);

    REQUIRE(*img->source_width == 12.f);
    REQUIRE(*img->source_height == 9.f);
    REQUIRE(*img->implicit_width == 12.f);
    REQUIRE(*img->implicit_height == 9.f);
}

TEST_CASE("border_image stretches corners, edges and center by default")
{
    const auto colors = std::array<SkColor, 9>{
        SK_ColorRED,
        SK_ColorGREEN,
        SK_ColorBLUE,
        SK_ColorYELLOW,
        SK_ColorCYAN,
        SK_ColorMAGENTA,
        SkColorSetRGB(128, 128, 128),
        SkColorSetRGB(255, 128, 0),
        SK_ColorBLACK,
    };
    const auto file = write_png("stretch", 12, 12, [&](SkCanvas& c) {
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 3; ++col)
            {
                fill(c, col * 4, row * 4, 4, 4, colors[row * 3 + col]);
            }
        }
    });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();
    img->smooth = false;
    img->border_left = 4;
    img->border_top = 4;
    img->border_right = 4;
    img->border_bottom = 4;
    img->width = 40;
    img->height = 30;

    const auto surface = render(*img, 40, 30);

    REQUIRE(pixel(surface, 2, 2) == SK_ColorRED);       // top-left
    REQUIRE(pixel(surface, 20, 2) == SK_ColorGREEN);    // top edge
    REQUIRE(pixel(surface, 38, 2) == SK_ColorBLUE);     // top-right
    REQUIRE(pixel(surface, 2, 15) == SK_ColorYELLOW);   // left edge
    REQUIRE(pixel(surface, 20, 15) == SK_ColorCYAN);    // center
    REQUIRE(pixel(surface, 38, 15) == SK_ColorMAGENTA); // right edge
    REQUIRE(pixel(surface, 2, 28) ==
            SkColorSetRGB(128, 128, 128)); // bottom-left
    REQUIRE(pixel(surface, 20, 28) ==
            SkColorSetRGB(255, 128, 0));              // bottom edge
    REQUIRE(pixel(surface, 38, 28) == SK_ColorBLACK); // bottom-right
}

TEST_CASE(
    "border_image scales corner thickness down when the item is too small")
{
    const auto colors = std::array<SkColor, 9>{
        SK_ColorRED,
        SK_ColorGREEN,
        SK_ColorBLUE,
        SK_ColorYELLOW,
        SK_ColorCYAN,
        SK_ColorMAGENTA,
        SkColorSetRGB(128, 128, 128),
        SkColorSetRGB(255, 128, 0),
        SK_ColorBLACK,
    };
    const auto file = write_png("clamp", 12, 12, [&](SkCanvas& c) {
        for (int row = 0; row < 3; ++row)
        {
            for (int col = 0; col < 3; ++col)
            {
                fill(c, col * 4, row * 4, 4, 4, colors[row * 3 + col]);
            }
        }
    });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();
    img->smooth = false;
    img->border_left = 4;
    img->border_top = 4;
    img->border_right = 4;
    img->border_bottom = 4;
    img->width = 4;  // smaller than border_left + border_right (8)
    img->height = 4; // smaller than border_top + border_bottom (8)

    const auto surface = render(*img, 4, 4);

    REQUIRE(pixel(surface, 0, 0) == SK_ColorRED);
    REQUIRE(pixel(surface, 3, 0) == SK_ColorBLUE);
    REQUIRE(pixel(surface, 0, 3) == SkColorSetRGB(128, 128, 128));
    REQUIRE(pixel(surface, 3, 3) == SK_ColorBLACK);
}

TEST_CASE(
    "border_image repeat tiling keeps natural size and clips the last tile")
{
    // Five 1px columns, no border: the whole image is the single center
    // cell, so horizontal_tile_mode alone controls its horizontal tiling.
    const auto file = write_png("repeat", 5, 2, [](SkCanvas& c) {
        fill(c, 0, 0, 1, 2, SK_ColorRED);
        fill(c, 1, 0, 1, 2, SK_ColorGREEN);
        fill(c, 2, 0, 1, 2, SK_ColorBLUE);
        fill(c, 3, 0, 1, 2, SK_ColorYELLOW);
        fill(c, 4, 0, 1, 2, SK_ColorMAGENTA);
    });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();
    img->smooth = false;
    img->horizontal_tile_mode = border_image::tile_mode_t::repeat;
    img->width = 8;
    img->height = 4;

    const auto surface = render(*img, 8, 4);

    REQUIRE(pixel(surface, 0, 2) == SK_ColorRED); // tile 0 start
    REQUIRE(pixel(surface, 4, 2) ==
            SK_ColorMAGENTA); // tile 0 end (natural width 5)
    REQUIRE(pixel(surface, 5, 2) == SK_ColorRED); // tile 1 starts unscaled
}

TEST_CASE("border_image round tiling rescales so whole tiles fit")
{
    // 6 / 5 rounds to 1 but ceils to 2. QML Round must therefore shrink this
    // to two 3px tiles instead of enlarging one tile to 6px.
    const auto file = write_png("round", 5, 2, [](SkCanvas& c) {
        fill(c, 0, 0, 1, 2, SK_ColorRED);
        fill(c, 1, 0, 1, 2, SK_ColorGREEN);
        fill(c, 2, 0, 1, 2, SK_ColorBLUE);
        fill(c, 3, 0, 1, 2, SK_ColorYELLOW);
        fill(c, 4, 0, 1, 2, SK_ColorMAGENTA);
    });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();
    img->smooth = false;
    img->horizontal_tile_mode = border_image::tile_mode_t::round;
    img->width = 6;
    img->height = 4;

    const auto surface = render(*img, 6, 4);

    REQUIRE(pixel(surface, 0, 2) == SK_ColorRED);
    REQUIRE(pixel(surface, 3, 2) ==
            SK_ColorRED); // second shrunken tile starts at x=3
}

TEST_CASE("border_image tiles translated edge cells on both axes")
{
    const auto file = write_png("translated", 5, 5, [](SkCanvas& c) {
        c.clear(SK_ColorCYAN);

        fill(c, 1, 0, 1, 1, SK_ColorRED);
        fill(c, 2, 0, 1, 1, SK_ColorGREEN);
        fill(c, 3, 0, 1, 1, SK_ColorBLUE);
        fill(c, 1, 4, 1, 1, SK_ColorRED);
        fill(c, 2, 4, 1, 1, SK_ColorGREEN);
        fill(c, 3, 4, 1, 1, SK_ColorBLUE);

        fill(c, 0, 1, 1, 1, SK_ColorYELLOW);
        fill(c, 0, 2, 1, 1, SK_ColorMAGENTA);
        fill(c, 0, 3, 1, 1, SK_ColorBLACK);
        fill(c, 4, 1, 1, 1, SK_ColorYELLOW);
        fill(c, 4, 2, 1, 1, SK_ColorMAGENTA);
        fill(c, 4, 3, 1, 1, SK_ColorBLACK);
    });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();
    img->smooth = false;
    img->border_left = img->border_top = 1;
    img->border_right = img->border_bottom = 1;
    img->horizontal_tile_mode = border_image::tile_mode_t::repeat;
    img->vertical_tile_mode = border_image::tile_mode_t::round;
    img->width = 8;
    img->height = 7;

    const auto surface = render(*img, 8, 7);

    REQUIRE(pixel(surface, 1, 0) == SK_ColorRED);
    REQUIRE(pixel(surface, 3, 0) == SK_ColorBLUE);
    REQUIRE(pixel(surface, 4, 0) == SK_ColorRED);
    REQUIRE(pixel(surface, 0, 1) == SK_ColorYELLOW);
    REQUIRE(pixel(surface, 0, 3) == SK_ColorYELLOW);
}

TEST_CASE("border_image reloads after source changes")
{
    const auto first = write_png("reload-first", 2, 2,
                                 [](SkCanvas& c) { c.clear(SK_ColorRED); });
    const auto second = write_png("reload-second", 3, 1,
                                  [](SkCanvas& c) { c.clear(SK_ColorBLUE); });

    auto img = make_ptr<border_image>();
    img->smooth = false;
    img->source = first.path.string();

    auto surface = render(*img, 3, 2);
    REQUIRE(*img->source_width == 2.f);
    REQUIRE(*img->source_height == 2.f);
    REQUIRE(pixel(surface, 0, 0) == SK_ColorRED);

    img->source = second.path.string();
    surface = render(*img, 3, 2);

    REQUIRE(*img->source_width == 3.f);
    REQUIRE(*img->source_height == 1.f);
    REQUIRE(*img->implicit_width == 3.f);
    REQUIRE(*img->implicit_height == 1.f);
    REQUIRE(pixel(surface, 0, 0) == SK_ColorBLUE);
}

TEST_CASE("border_image smooth selects linear filtering")
{
    const auto file = write_png("smooth", 2, 1, [](SkCanvas& c) {
        fill(c, 0, 0, 1, 1, SK_ColorBLACK);
        fill(c, 1, 0, 1, 1, SK_ColorWHITE);
    });

    auto img = make_ptr<border_image>();
    img->source = file.path.string();
    img->width = 4;
    img->height = 1;

    const auto smooth_pixel = pixel(render(*img, 4, 1), 1, 0);
    REQUIRE(SkColorGetR(smooth_pixel) > 0);
    REQUIRE(SkColorGetR(smooth_pixel) < 255);

    img->smooth = false;
    REQUIRE(pixel(render(*img, 4, 1), 1, 0) == SK_ColorBLACK);
}

TEST_CASE("border_image reports failed sources once and recovers",
          "[resources]")
{
    diagnostic_capture capture;
    const auto valid = write_png("diagnostics-valid", 4, 3,
                                 [](SkCanvas& c) { c.clear(SK_ColorRED); });
    temp_file invalid{temp_png_path("diagnostics-invalid")};
    SECTION("missing file") {}
    SECTION("undecodable file")
    {
        std::ofstream output(invalid.path);
        output << "This is not an image";
    }

    auto img = make_ptr<border_image>();
    img->width = 4;
    img->height = 3;
    img->source = valid.path.string();
    REQUIRE(pixel(render(*img, 4, 3), 0, 0) == SK_ColorRED);
    REQUIRE(capture.messages.empty());

    img->source = invalid.path.string();
    REQUIRE(pixel(render(*img, 4, 3), 0, 0) == SK_ColorTRANSPARENT);
    REQUIRE(*img->source_width == 0);
    REQUIRE(*img->source_height == 0);
    REQUIRE(*img->implicit_width == 0);
    REQUIRE(*img->implicit_height == 0);
    REQUIRE(capture.messages.size() == 1);
    REQUIRE(capture.messages.front().category ==
            diagnostic_category::resources);
    REQUIRE(capture.messages.front().message.find(invalid.path.string()) !=
            std::string::npos);
    render(*img, 4, 3);
    REQUIRE(capture.messages.size() == 1);

    img->source = "";
    render(*img, 4, 3);
    REQUIRE(capture.messages.size() == 1);
    img->source = valid.path.string();
    REQUIRE(pixel(render(*img, 4, 3), 0, 0) == SK_ColorRED);
    REQUIRE(*img->source_width == 4);
    REQUIRE(*img->source_height == 3);
    REQUIRE(capture.messages.size() == 1);
}
