#include <circle/border_image.hpp>
#include <circle/controls/button.hpp>
#include <circle/diagnostics.hpp>
#include <circle/image.hpp>
#include <circle/image_cache.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkStream.h>
#include <include/core/SkSurface.h>
#include <include/encode/SkPngEncoder.h>

#include <catch2/catch.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

namespace {

struct temporary_png
{
    explicit temporary_png(int width, int height)
        : path{std::filesystem::temp_directory_path() /
               ("circle-image-" +
                std::to_string(std::chrono::steady_clock::now()
                                   .time_since_epoch()
                                   .count()) +
                "-" + std::to_string(width) + "x" + std::to_string(height) +
                ".png")}
    {
        const auto surface =
            SkSurfaces::Raster(SkImageInfo::MakeN32Premul(width, height));
        surface->getCanvas()->clear(SK_ColorBLUE);
        const auto encoded = SkPngEncoder::Encode(
            nullptr, surface->makeImageSnapshot().get(), {});
        REQUIRE(encoded);
        SkFILEWStream stream(path.string().c_str());
        REQUIRE(stream.write(encoded->data(), encoded->size()));
    }
    ~temporary_png()
    {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }

    std::filesystem::path path;
};

void settle(runtime& host, const std::function<bool()>& done)
{
    for (int attempt = 0; attempt < 1000 && !done(); ++attempt)
    {
        host.advance(0ms);
        std::this_thread::sleep_for(1ms);
    }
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

TEST_CASE("Synchronous images report status and share the decode cache")
{
    runtime host;
    temporary_png file{12, 7};
    auto first = make_ptr<image>();
    REQUIRE(*first->status == image::null);
    first->source = file.path.string();
    first->polish_tree();
    REQUIRE(*first->status == image::ready);
    REQUIRE(*first->progress == 1.0f);
    REQUIRE(*first->source_width == 12);
    REQUIRE(host.images().count() == 1);
    REQUIRE(host.images().size() == 12u * 7u * 4u);

    auto second = make_ptr<image>();
    second->source = file.path.string();
    second->polish_tree();
    REQUIRE(*second->status == image::ready);
    REQUIRE(second->texture({}).shares_storage_with(first->texture({})));

    host.images().set_capacity(100);
    REQUIRE(host.images().count() == 0);
    auto uncached = make_ptr<image>();
    uncached->cache = false;
    uncached->source = file.path.string();
    uncached->polish_tree();
    REQUIRE(*uncached->status == image::ready);
    REQUIRE(host.images().count() == 0);
}

TEST_CASE("Asynchronous images decode off the owner thread")
{
    runtime host;
    temporary_png file{20, 10};
    auto picture = make_ptr<image>();
    picture->asynchronous = true;
    picture->fill_mode = image::preserve_aspect_fit;
    picture->width = 40;
    picture->source = file.path.string();
    REQUIRE(*picture->status == image::loading);
    REQUIRE(*picture->implicit_width == 0);
    settle(host, [&] { return *picture->status != image::loading; });
    REQUIRE(*picture->status == image::ready);
    REQUIRE(*picture->implicit_width == 20);
    REQUIRE(*picture->height == 20);
    REQUIRE(host.pending_background_tasks() == 0);

    // A cached source is ready immediately even when asynchronous.
    auto again = make_ptr<image>();
    again->asynchronous = true;
    again->source = file.path.string();
    REQUIRE(*again->status == image::ready);
}

TEST_CASE("Failed, replaced and destroyed image loads stay contained")
{
    diagnostic_capture capture;
    runtime host;
    temporary_png file{4, 4};
    auto picture = make_ptr<image>();
    picture->asynchronous = true;
    picture->source = "/nonexistent/circle-missing.png";
    settle(host, [&] { return *picture->status != image::loading; });
    REQUIRE(*picture->status == image::error);
    REQUIRE(capture.messages.size() == 1);
    REQUIRE(capture.messages[0].category == diagnostic_category::resources);

    // A newer source wins over an older load still in flight.
    picture->source = "/nonexistent/other.png";
    picture->source = file.path.string();
    settle(host, [&] { return host.pending_background_tasks() == 0; });
    REQUIRE(*picture->status == image::ready);
    REQUIRE(*picture->source_width == 4);
    REQUIRE(capture.messages.size() == 1);

    host.images().clear();
    auto doomed = make_ptr<image>();
    doomed->asynchronous = true;
    doomed->source = file.path.string();
    doomed = {};
    settle(host, [&] { return host.pending_background_tasks() == 0; });
    REQUIRE(host.images().count() == 0);

    picture->source = std::string{};
    REQUIRE(*picture->status == image::null);
}

TEST_CASE("PreserveAspectCrop images crop to their bounds without clip")
{
    runtime host;
    temporary_png file{20, 10};
    scene view{30, 10};
    auto picture = view.content_item()->add<image>();
    picture->x = 10;
    picture->width = 10;
    picture->height = 10;
    picture->fill_mode = image::preserve_aspect_crop;
    picture->source = file.path.string();

    raster_target target{30, 10, 1};
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    const auto alpha_at = [&](int x) {
        return static_cast<const std::uint8_t*>(
            target.pixels())[5 * target.row_bytes() + x * 4 + 3];
    };
    REQUIRE(alpha_at(15) == 0xff);
    REQUIRE(alpha_at(6) == 0);
    REQUIRE(alpha_at(24) == 0);
}

TEST_CASE(
    "PreserveAspectFit derives the implicit dimension opposite a constraint")
{
    runtime host;
    temporary_png landscape{20, 10};
    temporary_png portrait{8, 16};
    property<unit> column_width{32};
    auto picture = make_ptr<image>();
    picture->fill_mode = image::preserve_aspect_fit;
    picture->width = BIND_EQ(column_width);
    picture->source = landscape.path.string();
    picture->polish_tree();
    REQUIRE(*picture->height == Approx(16));
    REQUIRE(*picture->implicit_width == Approx(20));
    REQUIRE(*picture->painted_height == Approx(16));

    column_width = 12;
    picture->polish_tree();
    REQUIRE(*picture->height == Approx(6));

    picture->fill_mode = image::stretch;
    picture->polish_tree();
    REQUIRE(*picture->height == Approx(10));
    picture->fill_mode = image::preserve_aspect_fit;
    picture->source = portrait.path.string();
    picture->polish_tree();
    REQUIRE(*picture->height == Approx(24));

    auto strip = make_ptr<image>();
    strip->fill_mode = image::preserve_aspect_fit;
    strip->height = 12;
    strip->source = portrait.path.string();
    strip->polish_tree();
    REQUIRE(*strip->width == Approx(6));
    REQUIRE(*strip->implicit_height == Approx(16));

    picture->height = *picture->height;
    picture->polish_tree();
    REQUIRE(*picture->implicit_height == Approx(16));
    column_width = 8;
    picture->polish_tree();
    REQUIRE(*picture->height == Approx(24));
    REQUIRE(*picture->painted_height == Approx(16));

    strip->source = std::string{};
    strip->polish_tree();
    REQUIRE(*strip->width == Approx(0));
    REQUIRE(*strip->height == Approx(12));
}

TEST_CASE("An image larger than the allocation limit does not load", "[image]")
{
    runtime host;
    scene view{host, 100, 100};
    raster_target target{100, 100};
    std::vector<std::string> messages;
    const auto previous = set_diagnostic_handler(
        [&](const diagnostic& value) { messages.push_back(value.message); });
    const temporary_png picture{100, 50};
    CHECK(host.images().allocation_limit() ==
          image_cache::default_allocation_limit);
    host.images().set_allocation_limit(100 * 50 * 4 - 1);

    auto& root = *view.content_item();
    const auto path = picture.path.string();
    const auto shown = root.add<image>();
    shown->source = path;
    const auto later = root.add<image>();
    later->asynchronous = true;
    later->source = path;
    const auto border = root.add<border_image>();
    border->source = path;
    const auto press = root.add<button>();
    press->icon.source = path;
    settle(host, [&] {
        view.render(target);
        return later->status != image::loading;
    });
    CHECK(shown->status == image::error);
    CHECK(later->status == image::error);
    CHECK(*border->source_width == 0);
    CHECK(messages.size() == 4);
    for (const auto& message : messages)
    {
        CAPTURE(message);
        CHECK(message.find("allocation_limit") != std::string::npos);
    }

    host.images().set_allocation_limit(100 * 50 * 4);
    shown->source = "";
    shown->source = path;
    view.render(target);
    CHECK(shown->status == image::ready);
    host.images().set_allocation_limit(0);
    shown->cache = false;
    shown->source = "";
    shown->source = path;
    view.render(target);
    CHECK(shown->status == image::ready);
    set_diagnostic_handler(previous);
}
