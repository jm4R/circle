#include "private/gfx.hpp"
#include "private/render_device.hpp"
#include "private/texture_backend.hpp"
#include "sk_color_pixel.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <catch2/catch.hpp>
#include <chrono>
#include <circle/application.hpp>
#include <circle/border_image.hpp>
#include <circle/conical_gradient.hpp>
#include <circle/drop_shadow.hpp>
#include <circle/glow.hpp>
#include <circle/inner_shadow.hpp>
#include <circle/multi_effect.hpp>
#include <circle/opacity_mask.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_glow.hpp>
#include <circle/render_target.hpp>
#include <circle/scene.hpp>
#include <circle/shader_effect.hpp>
#include <circle/shader_effect_source.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>
#include <cstdlib>
#include <filesystem>
#include <include/core/SkBitmap.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkStream.h>
#include <include/encode/SkPngEncoder.h>
#include <iostream>
#include <utility>

using namespace circle;

namespace {
struct test_window
{
    gfx::window_context ctx;
    test_window() { gfx::window_init(ctx, 128, 96); }
    ~test_window() { gfx::window_destroy(ctx); }
};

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

temp_file write_border_png()
{
    temp_file file{
        std::filesystem::temp_directory_path() /
        (std::string("circle-border-image-gpu-") +
         std::to_string(
             std::chrono::steady_clock::now().time_since_epoch().count()) +
         ".png")};
    const auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(5, 2));
    REQUIRE(surface);
    SkPaint paint;
    for (int x = 0; x < 5; ++x)
    {
        paint.setColor(x == 1 || x == 4 ? SK_ColorRED : SK_ColorBLUE);
        surface->getCanvas()->drawRect(SkRect::MakeXYWH(x, 0, 1, 2), paint);
    }
    const auto encoded =
        SkPngEncoder::Encode(nullptr, surface->makeImageSnapshot().get(), {});
    REQUIRE(encoded);
    SkFILEWStream stream(file.path.string().c_str());
    REQUIRE(stream.write(encoded->data(), encoded->size()));
    return file;
}

SkColor pixel(const gfx::texture& texture, int x, int y)
{
    const auto pixels = texture.read_pixels();
    REQUIRE(pixels);
    const auto* p = reinterpret_cast<const std::uint8_t*>(
        pixels.data.data() + y * pixels.row_bytes + x * 4);
    return SkColorSetARGB(p[3], p[0], p[1], p[2]);
}

gfx::texture render(item& root, gfx::context ctx, int w = 128, int h = 96)
{
    auto surface = gfx::make_surface(ctx, w, h);
    REQUIRE(surface);
    ctx.canvas = surface->getCanvas();
    ctx.canvas->clear(SK_ColorTRANSPARENT);
    root.polish_tree();
    root.render(ctx);
    return gfx::texture_access::make(surface->makeImageSnapshot(),
                                     {0, 0, float(w), float(h)},
                                     gfx::device_of(ctx));
}
} // namespace

TEST_CASE("Port compatibility effects render on Ganesh", "[gpu][port-effects]")
{
    application app;
    test_window window;
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20;
    source->color = white;
    trackable<drop_shadow> shadow;
    shadow->width = shadow->height = 20;
    shadow->source = source;
    shadow->radius = 0;
    shadow->horizontal_offset = 25;
    shadow->color = red;
    auto result = render(*shadow, window.ctx);
    REQUIRE(result.gpu_backed());
    REQUIRE(pixel(result, 10, 10) == SK_ColorWHITE);
    REQUIRE(pixel(result, 35, 10) == SK_ColorRED);
    trackable<opacity_mask> mask;
    mask->width = mask->height = 20;
    mask->source = source;
    auto mask_source = make_ptr<rectangle>();
    mask_source->width = mask_source->height = 20;
    mask_source->color = argb(0x80000000);
    mask->mask_source = mask_source;
    REQUIRE(SkColorGetA(pixel(render(*mask, window.ctx), 10, 10)) >= 127);
    REQUIRE(SkColorGetA(pixel(render(*mask, window.ctx), 10, 10)) <= 128);
    trackable<conical_gradient> gradient;
    gradient->width = gradient->height = 80;
    gradient->gradient =
        circle::gradient{circle::orientation::vertical,
                         {gradient_stop{0, red}, gradient_stop{1, blue}}};
    result = render(*gradient, window.ctx);
    REQUIRE(result.gpu_backed());
    REQUIRE(SkColorGetR(pixel(result, 65, 40)) >
            SkColorGetR(pixel(result, 15, 40)));
}

TEST_CASE("ShaderEffect evaluates SkSL samplers and uniforms on Ganesh",
          "[gpu][shader]")
{
    application app;
    test_window window;
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20;
    source->color = red;
    trackable<shader_effect> effect;
    effect->width = effect->height = 40;
    effect->fragment_shader = (std::filesystem::path(__FILE__).parent_path() /
                               "data/shaders/source.sksl")
                                  .string();
    property<unit> factor{.5};
    effect->bind_uniform("factor", factor);
    effect->set_sampler("source", source);
    const auto initial = render(*effect, window.ctx);
    REQUIRE(initial.gpu_backed());
    REQUIRE(SkColorGetA(pixel(initial, 20, 20)) >= 127);
    REQUIRE(SkColorGetA(pixel(initial, 20, 20)) <= 128);
    factor = 1;
    REQUIRE(pixel(render(*effect, window.ctx), 20, 20) == SK_ColorRED);
}

TEST_CASE("Each window keeps its own swap interval", "[gpu]")
{
    application app;
    test_window first;
    test_window second;
    const auto interval_of = [](test_window& window) {
        REQUIRE(gfx::begin_frame(window.ctx));
        int interval{-1};
        REQUIRE(SDL_GL_GetSwapInterval(&interval));
        return interval;
    };
    const int initial = interval_of(first);
    // Software drivers may not support swap intervals.
    if (!SDL_GL_SetSwapInterval(1) || interval_of(first) != 1)
    {
        WARN("Skipped: the driver does not support swap intervals");
        return;
    }
    REQUIRE(SDL_GL_SetSwapInterval(initial));
    gfx::set_vsync(first.ctx, true);
    for (int frame = 0; frame < 3; ++frame)
    {
        REQUIRE(interval_of(first) == 1);
        REQUIRE(interval_of(first) == 1);
        REQUIRE(interval_of(second) == 0);
    }
    gfx::set_vsync(first.ctx, false);
    REQUIRE(interval_of(first) == 0);
}

TEST_CASE("Ganesh surfaces, effects and window lifecycle", "[gpu]")
{
    application app;
    app.fonts().set_emergency_family("Roboto");
    test_window first;
    test_window second;
    REQUIRE(gfx::device_of(first.ctx));
    REQUIRE(gfx::device_of(first.ctx) == gfx::device_of(second.ctx));
    std::cout << gfx::renderer_name(first.ctx) << '\n';
    if (std::getenv("CIRCLE_REQUIRE_HARDWARE"))
    {
        REQUIRE(gfx::hardware_accelerated(first.ctx));
    }

    const auto border_file = write_border_png();
    trackable<border_image> border;
    border->source = border_file.path.string();
    border->smooth = false;
    border->border_left = 1;
    border->border_right = 1;
    border->horizontal_tile_mode = border_image::tile_mode_t::repeat;
    border->width = 8;
    border->height = 4;
    const auto border_result = render(*border, first.ctx, 8, 4);
    REQUIRE(border_result.gpu_backed());
    REQUIRE(pixel(border_result, 0, 2) == SK_ColorBLUE);
    REQUIRE(pixel(border_result, 1, 2) == SK_ColorRED);
    REQUIRE(pixel(border_result, 4, 2) == SK_ColorRED);
    REQUIRE(pixel(border_result, 7, 2) == SK_ColorRED);

    auto source = make_ptr<rectangle>();
    source->width = source->height = 40.f;
    source->color = red;
    source->layer.enabled = true;
    source->layer.live = false;
    const auto frozen = source->texture(first.ctx);
    REQUIRE(frozen.gpu_backed());
    REQUIRE(pixel(frozen, 5, 5) == SK_ColorRED);
    REQUIRE(source->texture(second.ctx).shares_storage_with(frozen));

    trackable<multi_effect> effect;
    effect->source = source;
    effect->x = effect->y = 20.f;
    effect->width = effect->height = 40.f;
    effect->shadow_enabled = true;
    effect->shadow_blur = 0.f;
    effect->shadow_horizontal_offset = 15.f;
    effect->shadow_vertical_offset = 15.f;
    auto result = render(*effect, first.ctx);
    REQUIRE(result.gpu_backed());
    REQUIRE(pixel(result, 30, 30) == SK_ColorRED);
    REQUIRE(pixel(result, 70, 70) == SK_ColorBLACK);
    REQUIRE_FALSE(*effect->has_proxy_source);
    effect->blur_enabled = true;
    effect->blur = .6f;
    result = render(*effect, first.ctx);
    REQUIRE(SkColorGetA(pixel(result, 17, 40)) > 0);
    effect->blur_enabled = false;
    effect->shadow_enabled = false;
    effect->saturation = -1.f;
    const auto gray = pixel(render(*effect, first.ctx), 30, 30);
    REQUIRE(SkColorGetR(gray) == Approx(SkColorGetG(gray)).margin(1));

    auto mask = make_ptr<rectangle>();
    mask->width = mask->height = 40.f;
    mask->radius = 20.f;
    effect->mask_source = mask;
    effect->mask_enabled = true;
    result = render(*effect, first.ctx);
    REQUIRE(SkColorGetA(pixel(result, 21, 21)) == 0);
    REQUIRE(SkColorGetA(pixel(result, 40, 40)) == 255);
    effect->mask_inverted = true;
    REQUIRE(SkColorGetA(pixel(render(*effect, first.ctx), 40, 40)) == 0);
    effect->mask_enabled = false;

    trackable<inner_shadow> inset;
    inset->source = source;
    inset->width = inset->height = 40.f;
    inset->radius = 10.f;
    inset->horizontal_offset = 4.f;
    auto inset_result = render(*inset, first.ctx);
    REQUIRE(inset_result.gpu_backed());
    REQUIRE(SkColorGetA(pixel(inset_result, 20, 20)) == 255);
    REQUIRE(SkColorGetR(pixel(inset_result, 2, 20)) <
            SkColorGetR(pixel(inset_result, 20, 20)));

    trackable<glow> halo;
    halo->source = source;
    halo->x = halo->y = 30.f;
    halo->width = halo->height = 40.f;
    halo->radius = 10.f;
    halo->color = green;
    auto halo_result = render(*halo, first.ctx);
    REQUIRE(halo_result.gpu_backed());
    REQUIRE(SkColorGetG(pixel(halo_result, 25, 50)) > 0);

    trackable<rectangular_glow> rectangular_halo;
    rectangular_halo->x = rectangular_halo->y = 30.f;
    rectangular_halo->width = 40.f;
    rectangular_halo->height = 30.f;
    rectangular_halo->glow_radius = 10.f;
    rectangular_halo->color = blue;
    const auto rectangular_result = render(*rectangular_halo, first.ctx);
    REQUIRE(rectangular_result.gpu_backed());
    REQUIRE(SkColorGetB(pixel(rectangular_result, 50, 27)) > 0);

    for (auto* ctx : {&first.ctx, &second.ctx, &first.ctx})
    {
        REQUIRE(gfx::begin_frame(*ctx));
        ctx->canvas->clear(SK_ColorWHITE);
        effect->render(*ctx);
        SkColor background{};
        REQUIRE(ctx->surface->readPixels(sk_color_pixel_info(), &background,
                                         sizeof(background), 2, 2));
        REQUIRE(background == SK_ColorWHITE);
        gfx::flush(*ctx);
        REQUIRE(ctx->uploaded_bytes == 0);
    }
    const auto allocations = gfx::device_of(first.ctx)->allocations();
    REQUIRE(gfx::begin_frame(first.ctx));
    effect->render(first.ctx);
    gfx::flush(first.ctx);
    REQUIRE(gfx::device_of(first.ctx)->allocations() == allocations);

    gfx::window_resize(first.ctx, 256, 192);
    REQUIRE(gfx::window_sync(first.ctx));
    REQUIRE(gfx::begin_frame(first.ctx));
    int pw{}, ph{};
    REQUIRE(gfx::window_size_in_pixels(first.ctx, pw, ph));
    REQUIRE(first.ctx.surface->width() == pw);
    REQUIRE(first.ctx.surface->height() == ph);
    REQUIRE(first.ctx.device_pixel_ratio == Approx(pw / 256.f));
    auto hi = first.ctx;
    hi.device_pixel_ratio = 2.f;
    source->layer.source_rect = rect{};
    auto high_density = source->texture(hi);
    REQUIRE(high_density.width() == 80);
    REQUIRE(high_density.gpu_backed());

    auto label = make_ptr<text>();
    label->text = "GPU";
    label->font.pixel_size = 32;
    label->layer.enabled = true;
    auto attached = make_ptr<multi_effect>();
    attached->shadow_enabled = true;
    label->layer.effect = attached;
    auto text_pixels = render(*label, first.ctx).read_pixels();
    REQUIRE(text_pixels);
    int covered{};
    for (std::uint32_t y = 0; y < text_pixels.height; ++y)
    {
        for (std::uint32_t x = 0; x < text_pixels.width; ++x)
        {
            covered +=
                static_cast<std::uint8_t>(
                    text_pixels.data[y * text_pixels.row_bytes + x * 4 + 3]) >
                0;
        }
    }
    REQUIRE(covered > 100);

    // Losing a device invalidates even frozen snapshots; windows recover
    // together.
    auto old_device = gfx::device_of(first.ctx);
    old_device->shutdown();
    REQUIRE_FALSE(frozen.read_pixels());
    REQUIRE(gfx::begin_frame(first.ctx));
    REQUIRE(gfx::device_of(first.ctx) != old_device);
    REQUIRE(gfx::begin_frame(second.ctx));
    REQUIRE(gfx::device_of(second.ctx) == gfx::device_of(first.ctx));
    REQUIRE(source->texture(first.ctx).gpu_backed());
    REQUIRE(pixel(render(*effect, first.ctx), 40, 40) != SK_ColorTRANSPARENT);

    auto survivor = source->texture(first.ctx);
    gfx::window_destroy(first.ctx);
    REQUIRE(pixel(survivor, 10, 10) == SK_ColorRED);
    REQUIRE(gfx::begin_frame(second.ctx));
    effect->render(second.ctx);
    gfx::flush(second.ctx);

    {
        struct observable_window : window
        {
            using window::handle_sdl_event;
            using window::window;
        };
        const auto previous_windows = gfx::window_ids();
        observable_window public_window(80, 60);
        const auto windows = gfx::window_ids();
        SDL_WindowID id{};
        for (const auto candidate : windows)
        {
            if (std::find(previous_windows.begin(), previous_windows.end(),
                          candidate) == previous_windows.end())
            {
                id = candidate;
            }
        }
        REQUIRE(id != 0);
        SDL_Event pixel_event{};
        pixel_event.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
        pixel_event.window.windowID = id;
        pixel_event.window.data1 = 160;
        pixel_event.window.data2 = 120;
        public_window.handle_sdl_event(pixel_event);
        REQUIRE(*public_window.width == 80.f);
        REQUIRE(*public_window.height == 60.f);
        public_window.width = 120.f;
        public_window.height = 90.f;
        auto panel = public_window.content_item()->add<rectangle>();
        panel->width = panel->height = 40.f;
        panel->color = blue;
        const auto snapshot = public_window.snapshot();
        REQUIRE(snapshot.width() ==
                Approx(120 * public_window.device_pixel_ratio()));
        REQUIRE(pixel(snapshot, 10, 10) == SK_ColorBLUE);
    }

    // Same animated effect workload, synchronized at the end of each timed
    // batch.
    source->layer.live = true;
    source->width = source->height = 400.f;
    effect->width = effect->height = 400.f;
    effect->blur_enabled = effect->shadow_enabled = true;
    effect->shadow_blur = 1.f;
    effect->saturation = 0.f;
    auto benchmark = [&](gfx::context ctx) {
        auto surface = gfx::make_surface(ctx, 512, 512);
        ctx.canvas = surface->getCanvas();
        for (int i = 0; i < 10; ++i)
        {
            effect->blur = .2f + i * .01f;
            effect->render(ctx);
        }
        if (gfx::device_of(ctx))
        {
            gfx::device_of(ctx)->submit(true);
        }
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 120; ++i)
        {
            ctx.canvas->clear(SK_ColorTRANSPARENT);
            effect->blur = .2f + (i % 60) * .01f;
            effect->render(ctx);
        }
        if (gfx::device_of(ctx))
        {
            gfx::device_of(ctx)->submit(true);
        }
        return std::chrono::duration<double, std::milli>(
                   std::chrono::steady_clock::now() - start)
                   .count() /
               120;
    };
    const auto gpu_ms = benchmark(second.ctx);
    const auto cpu_ms = benchmark({});
    std::cout
        << "Animated blur+shadow 512x512, 120 frames (no presentation): GPU "
        << gpu_ms << " ms/frame; raster " << cpu_ms << " ms/frame\n";
    REQUIRE_FALSE(source->texture({}).gpu_backed());
    REQUIRE(source->texture(second.ctx).gpu_backed());
    gfx::window_destroy(second.ctx);
    // All presentation windows are gone; the snapshot keeps its device alive.
    REQUIRE(pixel(survivor, 10, 10) == SK_ColorRED);
}

TEST_CASE("Scene renders into a GPU texture target", "[gpu]")
{
    application app;
    scene view{64, 32};
    auto panel = view.content_item()->add<rectangle>();
    panel->width = 32;
    panel->height = 32;
    panel->color = color{0, 0, 0xff};
    auto halo = view.content_item()->add<rectangular_glow>();
    halo->x = 44;
    halo->y = 8;
    halo->width = halo->height = 12;
    halo->glow_radius = 4;
    halo->color = color{0, 0xff, 0};

    texture_target target{64, 32, 2.0f};
    REQUIRE(target.pixel_width() == 128);
    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    const auto frame = target.texture();
    REQUIRE(frame.gpu_backed());
    REQUIRE(frame.bounds.width == 64.f);
    REQUIRE(pixel(frame, 20, 20) == SK_ColorBLUE);
    REQUIRE(SkColorGetA(pixel(frame, 100, 4)) == 0);
    REQUIRE(SkColorGetG(pixel(frame, 100, 28)) > 0);

    target.resize(32, 16);
    REQUIRE(view.render(target) == render_result::rendered);
    REQUIRE(target.texture().width() == 32);
}
