#include "sk_color_pixel.hpp"
#include <catch2/catch.hpp>
#include <chrono>
#include <circle/drop_shadow.hpp>
#include <circle/flickable.hpp>
#include <circle/glow.hpp>
#include <circle/image.hpp>
#include <circle/inner_shadow.hpp>
#include <circle/multi_effect.hpp>
#include <circle/opacity_mask.hpp>
#include <circle/rectangle.hpp>
#include <circle/shader_effect_source.hpp>
#include <circle/text.hpp>
#include <cmath>
#include <filesystem>
#include <include/core/SkCanvas.h>
#include <include/core/SkData.h>
#include <include/core/SkStream.h>
#include <include/core/SkSurface.h>
#include <include/encode/SkPngEncoder.h>

using namespace circle;

namespace {
sk_sp<SkSurface> render(item& root, int w = 100, int h = 100)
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
SkColor pixel(const gfx::texture& texture, int x, int y)
{
    REQUIRE(texture);
    SkColor result{};
    const auto pixels = texture.read_pixels();
    REQUIRE(pixels);
    const auto* p = reinterpret_cast<const std::uint8_t*>(
        pixels.data.data() + y * pixels.row_bytes + x * 4);
    result = SkColorSetARGB(p[3], p[0], p[1], p[2]);
    return result;
}
class hit_rectangle : public rectangle
{
public:
    bool is_mouse_target() const override { return true; }
};
} // namespace

TEST_CASE("image publishes natural size before hidden source capture",
          "[effects]")
{
    const auto path =
        std::filesystem::temp_directory_path() /
        ("circle-effects-" +
         std::to_string(
             std::chrono::steady_clock::now().time_since_epoch().count()) +
         ".png");
    struct cleanup
    {
        std::filesystem::path path;
        ~cleanup()
        {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
    } file{path};
    {
        const auto surface =
            SkSurfaces::Raster(SkImageInfo::MakeN32Premul(8, 6));
        surface->getCanvas()->clear(SK_ColorRED);
        const auto encoded = SkPngEncoder::Encode(
            nullptr, surface->makeImageSnapshot().get(), {});
        REQUIRE(encoded);
        SkFILEWStream stream(path.string().c_str());
        REQUIRE(stream.write(encoded->data(), encoded->size()));
    }
    auto source = make_ptr<circle::image>();
    source->source = path.string();
    source->visible = false;
    trackable<multi_effect> effect;
    effect->source = source;
    effect->anchors.fill(source);
    REQUIRE(pixel(render(*effect), 3, 3) == SK_ColorRED);
    REQUIRE(*source->width == 8.f);
    REQUIRE(*source->height == 6.f);
    REQUIRE_FALSE(*effect->has_proxy_source);
    const auto first = source->texture({});
    render(*effect);
    REQUIRE(source->texture({}).shares_storage_with(first));
    source->layer.enabled = true;
    REQUIRE(pixel(render(*effect), 3, 3) == SK_ColorRED);
    REQUIRE_FALSE(*effect->has_proxy_source);
    source->source = std::string{};
    REQUIRE(SkColorGetA(pixel(render(*effect), 3, 3)) == 0);
    REQUIRE(*source->width == 0.f);
}

TEST_CASE("inner shadow is clipped to arbitrary source alpha", "[effects]")
{
    auto source = make_ptr<item>();
    source->width = source->height = 60.f;
    source->opacity = 0.f;
    source->layer.enabled = true;
    auto shape = source->add<rectangle>();
    shape->x = shape->y = 10.f;
    shape->width = shape->height = 40.f;
    shape->radius = 20.f;
    shape->color = red;

    trackable<inner_shadow> effect;
    effect->source = source;
    effect->width = effect->height = 60.f;
    effect->radius = 12.f;
    effect->horizontal_offset = 5.f;
    effect->vertical_offset = 5.f;
    auto result = render(*effect, 60, 60);

    REQUIRE(SkColorGetA(pixel(result, 5, 30)) == 0);
    REQUIRE(SkColorGetA(pixel(result, 10, 10)) == 0);
    REQUIRE(pixel(result, 30, 30) == SK_ColorRED);
    REQUIRE(SkColorGetR(pixel(result, 13, 30)) <
            SkColorGetR(pixel(result, 47, 30)));
    REQUIRE(SkColorGetA(pixel(result, 13, 30)) == 255);

    const auto snapshot = source->texture({});
    effect->spread = 1.f;
    result = render(*effect, 60, 60);
    REQUIRE(SkColorGetR(pixel(result, 18, 30)) < 255);
    REQUIRE(source->texture({}).shares_storage_with(snapshot));

    shape->visible = false;
    REQUIRE(SkColorGetA(pixel(render(*effect, 60, 60), 30, 30)) == 0);
}

TEST_CASE("inner shadow handles source destruction and dependency cycles",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = white;
    trackable<inner_shadow> effect;
    effect->source = source;
    effect->width = effect->height = 20.f;
    REQUIRE(SkColorGetA(pixel(render(*effect), 10, 10)) == 255);
    source = nullptr;
    REQUIRE(SkColorGetA(pixel(render(*effect), 10, 10)) == 0);
    effect->source = effect;
    REQUIRE(SkColorGetA(pixel(render(*effect), 10, 10)) == 0);
}

TEST_CASE("multi effect captures source alpha rather than its rectangle",
          "[effects]")
{
    auto source = make_ptr<item>();
    source->width = source->height = 30.f;
    source->opacity = 0.f;
    auto shape = source->add<rectangle>();
    shape->width = shape->height = 10.f;
    shape->color = red;
    trackable<multi_effect> effect;
    effect->source = source;
    effect->width = effect->height = 30.f;
    effect->shadow_enabled = true;
    effect->shadow_blur = 0.f;
    effect->shadow_horizontal_offset = 12.f;
    effect->shadow_vertical_offset = 12.f;
    const auto result = render(*effect);
    REQUIRE(pixel(result, 5, 5) == SK_ColorRED);
    REQUIRE(pixel(result, 15, 15) == SK_ColorBLACK);
    REQUIRE(SkColorGetA(pixel(result, 27, 27)) == 0);
    REQUIRE(*effect->has_proxy_source);
}

TEST_CASE("multi effect reuses the item's layer", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 30.f;
    source->color = red;
    source->layer.enabled = true;
    trackable<multi_effect> effect;
    effect->source = source;
    effect->width = effect->height = 30.f;
    REQUIRE(pixel(render(*effect), 5, 5) == SK_ColorRED);
    REQUIRE_FALSE(*effect->has_proxy_source);
    const auto first = source->texture({});
    render(*effect);
    REQUIRE(source->texture({}).shares_storage_with(first));
    source->color = blue;
    REQUIRE(pixel(render(*effect), 5, 5) == SK_ColorBLUE);
    source->layer.enabled = false;
    render(*effect);
    REQUIRE(*effect->has_proxy_source);
}

TEST_CASE("multi effect uses shader effect source's frozen texture",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    auto capture = make_ptr<shader_effect_source>();
    capture->source_item = source;
    capture->width = capture->height = 20.f;
    capture->live = false;
    trackable<multi_effect> effect;
    effect->source = capture;
    effect->width = effect->height = 20.f;
    REQUIRE(pixel(render(*effect), 5, 5) == SK_ColorRED);
    REQUIRE_FALSE(*effect->has_proxy_source);
    source->color = blue;
    REQUIRE(pixel(render(*effect), 5, 5) == SK_ColorRED);
    capture->schedule_update();
    REQUIRE(pixel(render(*effect), 5, 5) == SK_ColorBLUE);
}

TEST_CASE("multi effect blur pads visual bounds without changing layout",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    trackable<multi_effect> effect;
    effect->source = source;
    effect->x = effect->y = 30.f;
    effect->width = effect->height = 20.f;
    effect->blur_enabled = true;
    effect->blur_max = 12;
    effect->blur = 1.f;
    REQUIRE(*effect->item_rect == rect{-12, -12, 44, 44});
    REQUIRE(SkColorGetA(pixel(render(*effect), 28, 40)) > 0);
    REQUIRE(*effect->width == 20.f);
    effect->auto_padding_enabled = false;
    REQUIRE(SkColorGetA(pixel(render(*effect), 28, 40)) == 0);
    effect->padding_rect = rect{6, 8, 10, 12};
    REQUIRE(*effect->item_rect == rect{-6, -8, 36, 40});
}

TEST_CASE("multi effect color adjustments follow Qt ranges", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    trackable<multi_effect> effect;
    effect->source = source;
    effect->width = effect->height = 20.f;
    effect->saturation = -1.f;
    auto gray = pixel(render(*effect), 5, 5);
    REQUIRE(SkColorGetR(gray) == SkColorGetG(gray));
    REQUIRE(SkColorGetG(gray) == SkColorGetB(gray));
    REQUIRE(SkColorGetR(gray) == Approx(76).margin(1));
    effect->saturation = 0.f;
    effect->colorization = 1.f;
    effect->colorization_color = blue;
    auto tinted = pixel(render(*effect), 5, 5);
    REQUIRE(SkColorGetR(tinted) == 0);
    REQUIRE(SkColorGetB(tinted) == Approx(76).margin(1));
    effect->colorization = 0.f;
    effect->brightness = -1.f;
    REQUIRE(pixel(render(*effect), 5, 5) == SK_ColorBLACK);
    effect->brightness = 0.f;
    effect->contrast = -1.f;
    gray = pixel(render(*effect), 5, 5);
    REQUIRE(SkColorGetR(gray) == Approx(128).margin(1));
}

TEST_CASE("multi effect mask uses alpha with thresholds and inversion",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    auto mask = make_ptr<item>();
    mask->width = mask->height = 10.f;
    auto half = mask->add<rectangle>();
    half->width = 5.f;
    half->height = 10.f;
    trackable<multi_effect> effect;
    effect->source = source;
    effect->width = effect->height = 20.f;
    effect->mask_source = mask;
    effect->mask_enabled = true;
    auto result = render(*effect);
    REQUIRE(pixel(result, 3, 5) == SK_ColorRED);
    REQUIRE(SkColorGetA(pixel(result, 17, 5)) == 0);
    effect->mask_inverted = true;
    result = render(*effect);
    REQUIRE(SkColorGetA(pixel(result, 3, 5)) == 0);
    REQUIRE(pixel(result, 17, 5) == SK_ColorRED);
    effect->mask_inverted = false;
    effect->mask_threshold_max = .5f;
    REQUIRE(SkColorGetA(pixel(render(*effect), 3, 5)) == 0);
    half->color = color{0, 255, 0, 64};
    REQUIRE(pixel(render(*effect), 3, 5) == SK_ColorRED);
    half->color = color{0, 255, 0, 96};
    effect->mask_spread_at_min = .5f;
    effect->mask_threshold_min = .5f;
    const auto a = SkColorGetA(pixel(render(*effect), 3, 5));
    REQUIRE(a > 0);
    REQUIRE(a < 255);
}

TEST_CASE("layer effect applies source implicitly and preserves group opacity",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    source->opacity = .5f;
    auto effect = make_ptr<multi_effect>();
    effect->saturation = -1.f;
    source->layer.enabled = true;
    source->layer.effect = effect;
    auto result = pixel(render(*source), 5, 5);
    REQUIRE(SkColorGetA(result) == 128);
    REQUIRE(SkColorGetR(result) == SkColorGetG(result));
    REQUIRE_FALSE(*effect->has_proxy_source);
    effect->brightness = 1.f;
    REQUIRE(SkColorGetR(pixel(render(*source), 5, 5)) > SkColorGetR(result));
    effect = nullptr;
    result = pixel(render(*source), 5, 5);
    REQUIRE(SkColorGetR(result) == 128);
    REQUIRE(SkColorGetG(result) == 0);
}

TEST_CASE("multi effect destruction and dependency cycles are safe",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    auto effect = make_ptr<multi_effect>();
    effect->source = source;
    effect->width = effect->height = 20.f;
    render(*effect);
    source = nullptr;
    REQUIRE(SkColorGetA(pixel(render(*effect), 5, 5)) == 0);
    auto second = make_ptr<multi_effect>();
    second->width = second->height = 20.f;
    effect->source = second;
    second->source = effect;
    REQUIRE(SkColorGetA(pixel(render(*effect), 5, 5)) == 0);
    second->brightness = .5f;
    second = nullptr;
    REQUIRE(SkColorGetA(pixel(render(*effect), 5, 5)) == 0);
}

TEST_CASE("layers refresh after reparenting and former parent destruction",
          "[effects]")
{
    auto old = make_ptr<item>();
    old->width = old->height = 30.f;
    old->layer.enabled = true;
    auto child = old->add<rectangle>();
    child->width = child->height = 20.f;
    child->color = red;
    REQUIRE(pixel(old->texture({}), 5, 5) == SK_ColorRED);
    trackable<item> next;
    next->width = next->height = 30.f;
    next->layer.enabled = true;
    next->add(child);
    REQUIRE(SkColorGetA(pixel(old->texture({}), 5, 5)) == 0);
    old = nullptr;
    REQUIRE(child);
    child->width = 25.f;
    child->visible = false;
    REQUIRE(SkColorGetA(pixel(next->texture({}), 5, 5)) == 0);
    child->visible = true;
    REQUIRE(pixel(next->texture({}), 5, 5) == SK_ColorRED);
}

TEST_CASE("recursive frozen source samples the previous snapshot", "[effects]")
{
    auto root = make_ptr<item>();
    root->width = root->height = 40.f;
    auto shape = root->add<rectangle>();
    shape->width = shape->height = 10.f;
    shape->color = red;
    auto capture = root->add<shader_effect_source>();
    capture->source_item = root;
    capture->recursive = true;
    capture->live = false;
    capture->x = 10.f;
    capture->width = capture->height = 40.f;
    const auto first = capture->texture({});
    REQUIRE(pixel(first, 5, 5) == SK_ColorRED);
    REQUIRE(SkColorGetA(pixel(first, 15, 5)) == 0);
    capture->schedule_update();
    const auto second = capture->texture({});
    REQUIRE(pixel(second, 15, 5) == SK_ColorRED);
    REQUIRE(SkColorGetA(pixel(second, 25, 5)) == 0);
}

TEST_CASE("capture resolution tracks DPR and explicit texture size",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    gfx::context ctx;
    auto first = capture->texture(ctx);
    REQUIRE(first.width() == 20);
    ctx.device_pixel_ratio = 2.f;
    auto doubled = capture->texture(ctx);
    REQUIRE(doubled.width() == 40);
    REQUIRE(!doubled.shares_storage_with(first));
    capture->texture_size = size{10, 10};
    REQUIRE(capture->texture(ctx).width() == 10);
    ctx.device_pixel_ratio = 0.f;
    REQUIRE_FALSE(capture->texture(ctx));
}

TEST_CASE("layer live false freezes descendants and nested opacity composes",
          "[effects]")
{
    auto source = make_ptr<item>();
    source->width = source->height = 20.f;
    source->opacity = .5f;
    source->layer.enabled = true;
    source->layer.live = false;
    auto child = source->add<rectangle>();
    child->width = child->height = 20.f;
    child->color = red;
    child->layer.enabled = true;
    child->opacity = .5f;
    auto first = pixel(render(*source), 5, 5);
    REQUIRE(SkColorGetA(first) == 64);
    child->color = blue;
    REQUIRE(pixel(render(*source), 5, 5) == first);
    source->layer.schedule_update();
    auto second = pixel(render(*source), 5, 5);
    REQUIRE(SkColorGetA(second) == 64);
    REQUIRE(SkColorGetB(second) == 64);
}

TEST_CASE("effect changes reuse capture and two effects share a layer",
          "[effects]")
{
    class counted_rectangle : public rectangle
    {
    public:
        int draws{};

    protected:
        void draw(gfx::context ctx) override
        {
            ++draws;
            rectangle::draw(ctx);
        }
    };
    auto source = make_ptr<counted_rectangle>();
    source->width = source->height = 30.f;
    source->layer.enabled = true;
    trackable<multi_effect> first;
    first->width = first->height = 30.f;
    first->source = source;
    trackable<multi_effect> second;
    second->width = second->height = 30.f;
    second->source = source;
    render(*first);
    render(*second);
    REQUIRE(source->draws == 1);
    first->brightness = .4f;
    first->x = 12.f;
    render(*first);
    REQUIRE(source->draws == 1);
    source->color = blue;
    render(*second);
    REQUIRE(source->draws == 2);
    source->x = 8.f;
    source->opacity = .5f;
    render(*source);
    REQUIRE(source->draws == 2);
    auto attached = make_ptr<multi_effect>();
    source->layer.effect = attached;
    render(*source);
    REQUIRE(source->draws == 2);
    attached->brightness = .2f;
    render(*source);
    REQUIRE(source->draws == 2);
    source->color = red;
    render(*source);
    REQUIRE(source->draws == 3);
}

TEST_CASE("layer applies opacity once to overlapping children", "[effects]")
{
    trackable<item> root;
    root->width = root->height = 50.f;
    root->opacity = .5f;
    auto a = root->add<rectangle>();
    a->width = a->height = 30.f;
    a->color = red;
    auto b = root->add<rectangle>();
    b->x = 10.f;
    b->width = b->height = 30.f;
    b->color = blue;
    REQUIRE(SkColorGetA(pixel(render(*root), 15, 15)) > 180);
    root->layer.enabled = true;
    REQUIRE(SkColorGetA(pixel(render(*root), 15, 15)) == 128);
}

TEST_CASE("source captures hidden root in local coordinates", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 40.f;
    source->x = source->y = 90.f;
    source->rotation = 60.f;
    source->opacity = 0.f;
    source->visible = false;
    source->color = red;
    auto child = source->add<rectangle>();
    child->width = child->height = 10.f;
    child->opacity = .5f;
    child->color = blue;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    auto texture = capture->texture({});
    REQUIRE(pixel(texture, 20, 20) == SK_ColorRED);
    REQUIRE(SkColorGetR(pixel(texture, 5, 5)) > 100);
    child->visible = false;
    REQUIRE(pixel(capture->texture({}), 5, 5) == SK_ColorRED);
}

TEST_CASE("layer shares unchanged pixels and invalidates for descendants",
          "[effects]")
{
    trackable<item> root;
    root->width = root->height = 30.f;
    root->layer.enabled = true;
    auto child = root->add<rectangle>();
    child->width = child->height = 30.f;
    child->color = red;
    auto first = root->texture({});
    REQUIRE(root->texture({}).shares_storage_with(first));
    child->color = blue;
    auto second = root->texture({});
    REQUIRE(!second.shares_storage_with(first));
    REQUIRE(pixel(second, 5, 5) == SK_ColorBLUE);
    auto extra = make_ptr<rectangle>();
    extra->width = extra->height = 30.f;
    extra->color = green;
    root->add(extra);
    REQUIRE(pixel(root->texture({}), 5, 5) == SK_ColorGREEN);
    extra = nullptr;
    REQUIRE(pixel(root->texture({}), 5, 5) == SK_ColorBLUE);
}

TEST_CASE("layer of a fractional size is presented pixel for pixel",
          "[effects]")
{
    trackable<item> root;
    root->width = 155.33f;
    root->height = 10.4f;
    root->layer.enabled = true;
    for (int i = 0; i < 52; ++i)
    {
        auto stripe = root->add<rectangle>();
        stripe->x = i * 3;
        stripe->width = 1;
        stripe->height = i % 2 ? 11 : 5;
        stripe->color = black;
    }
    const float ratio = GENERATE(1.f, 1.5f, 2.f);
    root->layer.smooth = GENERATE(false, true);

    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(320, 32));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    surface->getCanvas()->scale(ratio, ratio);
    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    ctx.device_pixel_ratio = ratio;
    root->render(ctx);

    const auto captured = root->texture(ctx);
    REQUIRE(captured.width() == std::ceil(155.33f * ratio));
    REQUIRE(captured.height() == std::ceil(10.4f * ratio));
    int different = 0;
    for (std::uint32_t y = 0; y < captured.height(); y += 3)
    {
        for (std::uint32_t x = 0; x < captured.width(); ++x)
        {
            different += pixel(surface, x, y) != pixel(captured, x, y);
        }
    }
    REQUIRE(different == 0);
}

TEST_CASE("fractional position keeps every pixel column of a layer",
          "[effects]")
{
    trackable<item> root;
    root->width = 155.33f;
    root->height = 10;
    root->x = GENERATE(0.33f, 0.5f, 10.67f);
    root->layer.enabled = true;
    for (int i = 0; i < 52; ++i)
    {
        auto stripe = root->add<rectangle>();
        stripe->x = i * 3;
        stripe->width = 1;
        stripe->height = 10;
        stripe->antialiasing = false;
        stripe->color = black;
    }
    const auto result = render(*root, 180, 10);
    int columns = 0;
    for (int x = 0; x < 180; ++x)
    {
        columns += pixel(result, x, 5) == SK_ColorBLACK;
    }
    REQUIRE(columns == 52);
}

TEST_CASE("effect source of a fractional size is presented pixel for pixel",
          "[effects]")
{
    auto source = make_ptr<item>();
    source->width = 155.33f;
    source->height = 10.4f;
    for (int i = 0; i < 52; ++i)
    {
        auto stripe = source->add<rectangle>();
        stripe->x = i * 3;
        stripe->width = 1;
        stripe->height = i % 2 ? 11 : 5;
        stripe->color = black;
    }
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->width = *source->width;
    capture->height = *source->height;
    const float ratio = GENERATE(1.f, 1.5f, 2.f);
    capture->smooth = GENERATE(false, true);

    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(320, 32));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    surface->getCanvas()->scale(ratio, ratio);
    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    ctx.device_pixel_ratio = ratio;
    capture->render(ctx);

    const auto captured = capture->texture(ctx);
    REQUIRE(captured.width() == std::ceil(155.33f * ratio));
    REQUIRE(captured.height() == std::ceil(10.4f * ratio));
    int different = 0;
    for (std::uint32_t y = 0; y < captured.height(); y += 3)
    {
        for (std::uint32_t x = 0; x < captured.width(); ++x)
        {
            different += pixel(surface, x, y) != pixel(captured, x, y);
        }
    }
    REQUIRE(different == 0);
}

TEST_CASE("fractional position keeps every pixel column of an effect source",
          "[effects]")
{
    auto source = make_ptr<item>();
    source->width = 155.33f;
    source->height = 10;
    for (int i = 0; i < 52; ++i)
    {
        auto stripe = source->add<rectangle>();
        stripe->x = i * 3;
        stripe->width = 1;
        stripe->height = 10;
        stripe->antialiasing = false;
        stripe->color = black;
    }
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->width = *source->width;
    capture->height = *source->height;
    capture->x = GENERATE(0.33f, 0.5f, 10.67f);
    capture->smooth = false;
    const auto result = render(*capture, 180, 10);
    int columns = 0;
    for (int x = 0; x < 180; ++x)
    {
        columns += pixel(result, x, 5) == SK_ColorBLACK;
    }
    REQUIRE(columns == 52);
}

TEST_CASE("effect source fills its own size regardless of the texture size",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 10;
    source->color = red;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->smooth = false;
    capture->width = 40.5f;
    capture->height = 20;
    if (GENERATE(false, true))
    {
        capture->texture_size = size{4, 4};
    }
    const auto result = render(*capture);
    REQUIRE(pixel(result, 0, 0) == SK_ColorRED);
    REQUIRE(pixel(result, 40, 19) == SK_ColorRED);
    REQUIRE(SkColorGetA(pixel(result, 41, 19)) == 0);
    REQUIRE(SkColorGetA(pixel(result, 40, 20)) == 0);
    capture->width = 0;
    REQUIRE(SkColorGetA(pixel(render(*capture), 0, 0)) == 0);
}

namespace {
ptr<item> make_stripes(float width)
{
    auto source = make_ptr<item>();
    source->width = width;
    source->height = 20;
    for (int i = 0; i < 52; ++i)
    {
        auto stripe = source->add<rectangle>();
        stripe->x = i * 3;
        stripe->width = 1;
        stripe->height = 20;
        stripe->antialiasing = false;
        stripe->color = black;
    }
    return source;
}

sk_sp<SkSurface> render_at(item& effect, float ratio)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(400, 40));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorWHITE);
    surface->getCanvas()->scale(ratio, ratio);
    gfx::context ctx;
    ctx.canvas = surface->getCanvas();
    ctx.surface = surface.get();
    ctx.device_pixel_ratio = ratio;
    effect.polish_tree();
    effect.render(ctx);
    return surface;
}

int blurred_columns(item& effect, float ratio)
{
    const auto surface = render_at(effect, ratio);
    int blurred = 0;
    for (int i = 0; i < 52; ++i)
    {
        // Every second stripe starts on a whole pixel at 1.5 as well.
        if (ratio == 1.5f && i % 2)
        {
            continue;
        }
        const auto column = static_cast<int>(i * 3 * ratio);
        blurred += pixel(surface, column, 10) != SK_ColorBLACK;
    }
    return blurred;
}

template <typename T>
ptr<T> make_effect_for(const ptr<item>& source)
{
    auto effect = make_ptr<T>();
    effect->source = source;
    effect->width = *source->width;
    effect->height = *source->height;
    return effect;
}
} // namespace

TEST_CASE("effects keep content sharp at the source's own scale", "[effects]")
{
    const auto source = make_stripes(GENERATE(155.33f, 156.f));
    const float ratio = GENERATE(1.f, 1.5f, 2.f);
    CAPTURE(*source->width, ratio);

    SECTION("multi effect")
    {
        auto effect = make_effect_for<multi_effect>(source);
        REQUIRE(blurred_columns(*effect, ratio) == 0);
        effect->shadow_enabled = true;
        effect->shadow_horizontal_offset = 2.5f;
        REQUIRE(blurred_columns(*effect, ratio) == 0);
        effect->padding_rect = rect{1.3f, 1.3f, 2.6f, 2.6f};
        REQUIRE(blurred_columns(*effect, ratio) == 0);
    }
    SECTION("masked multi effect")
    {
        auto mask = make_ptr<rectangle>();
        mask->width = *source->width;
        mask->height = *source->height;
        auto effect = make_effect_for<multi_effect>(source);
        effect->mask_source = mask;
        effect->mask_enabled = true;
        REQUIRE(blurred_columns(*effect, ratio) == 0);
    }
    SECTION("multi effect on a layer")
    {
        source->layer.enabled = true;
        const auto plain = render_at(*source, ratio);
        auto effect = make_ptr<multi_effect>();
        source->layer.effect = effect;
        const auto with_effect = render_at(*source, ratio);
        int different = 0;
        for (int x = 0; x < plain->width(); ++x)
        {
            different += pixel(plain, x, 10) != pixel(with_effect, x, 10);
        }
        REQUIRE(different == 0);
        effect->shadow_enabled = true;
        effect->blur_max = 5;
        effect->blur_multiplier = .3f;
        REQUIRE(blurred_columns(*source, ratio) == 0);
    }
    SECTION("drop shadow")
    {
        auto effect = make_effect_for<drop_shadow>(source);
        effect->radius = 8;
        effect->horizontal_offset = GENERATE(0.f, 3.f, 2.5f);
        REQUIRE(blurred_columns(*effect, ratio) == 0);
        effect->transparent_border = false;
        REQUIRE(blurred_columns(*effect, ratio) == 0);
    }
    SECTION("glow")
    {
        auto effect = make_effect_for<glow>(source);
        effect->radius = 8;
        REQUIRE(blurred_columns(*effect, ratio) == 0);
    }
    SECTION("inner shadow")
    {
        auto effect = make_effect_for<inner_shadow>(source);
        effect->horizontal_offset = 2.5f;
        REQUIRE(blurred_columns(*effect, ratio) == 0);
    }
    SECTION("opacity mask")
    {
        auto mask = make_ptr<rectangle>();
        mask->width = *source->width;
        mask->height = *source->height;
        auto effect = make_effect_for<opacity_mask>(source);
        effect->mask_source = mask;
        REQUIRE(blurred_columns(*effect, ratio) == 0);
    }
}

TEST_CASE("effects at a fractional position are drawn from a whole pixel",
          "[effects]")
{
    const auto source = make_stripes(155.33f);
    const float ratio = GENERATE(1.f, 1.5f, 2.f);
    const float position = GENERATE(0.33f, 0.5f, 10.67f);
    CAPTURE(ratio, position);
    const auto require_snapped = [&](item& presented) {
        presented.x = position;
        presented.y = position;
        const auto fractional = render_at(presented, ratio);
        const float whole = std::round(position * ratio) / ratio;
        presented.x = whole;
        presented.y = whole;
        const auto expected = render_at(presented, ratio);
        int different = 0;
        for (int x = 0; x < expected->width(); ++x)
        {
            different += pixel(fractional, x, 20) != pixel(expected, x, 20);
        }
        REQUIRE(different == 0);
    };

    SECTION("multi effect")
    {
        auto effect = make_effect_for<multi_effect>(source);
        effect->shadow_enabled = GENERATE(false, true);
        require_snapped(*effect);
    }
    SECTION("multi effect on a layer")
    {
        auto effect = make_ptr<multi_effect>();
        source->layer.enabled = true;
        source->layer.effect = effect;
        require_snapped(*source);
    }
    SECTION("drop shadow")
    {
        require_snapped(*make_effect_for<drop_shadow>(source));
    }
    SECTION("glow")
    {
        require_snapped(*make_effect_for<glow>(source));
    }
    SECTION("inner shadow")
    {
        require_snapped(*make_effect_for<inner_shadow>(source));
    }
    SECTION("opacity mask")
    {
        auto effect = make_effect_for<opacity_mask>(source);
        effect->mask_source = source;
        require_snapped(*effect);
    }
}

TEST_CASE("a scaled effect keeps its fractional position", "[effects]")
{
    const auto source = make_stripes(156);
    auto effect = make_effect_for<multi_effect>(source);
    effect->transform_origin = item::top_left;
    effect->scale = 2;
    const auto at_position = [&](float x) {
        effect->x = x;
        return pixel(render_at(*effect, 1), 12, 10);
    };
    const auto fractional = at_position(0.5f);
    REQUIRE(fractional != at_position(0));
    REQUIRE(fractional != at_position(1));
}

TEST_CASE("a layer does not move or blur the content it captures", "[effects]")
{
    auto content = make_ptr<item>();
    content->width = 127.344f;
    content->height = 18.6f;
    for (int i = 0; i < 12; ++i)
    {
        auto label = content->add<text_item>();
        label->text = "Ag";
        label->x = i * 10.3f;
        label->font.pixel_size = 11;
        auto line = content->add<rectangle>();
        line->x = i * 10.3f;
        line->y = 15.4f;
        line->width = 5.7f;
        line->height = 1.5f;
        line->color = black;
    }
    const float ratio = GENERATE(1.f, 1.5f, 2.f);
    CAPTURE(ratio);
    const auto plain = render_at(*content, ratio);

    auto surface = plain;
    SECTION("item layer")
    {
        content->layer.enabled = true;
        content->layer.smooth = GENERATE(false, true);
        surface = render_at(*content, ratio);
    }
    SECTION("shader effect source")
    {
        trackable<shader_effect_source> capture;
        capture->source_item = content;
        capture->width = *content->width;
        capture->height = *content->height;
        surface = render_at(*capture, ratio);
    }
    int different = 0;
    for (int y = 0; y < plain->height(); ++y)
    {
        for (int x = 0; x < plain->width(); ++x)
        {
            const int expected = SkColorGetR(pixel(plain, x, y));
            const int actual = SkColorGetR(pixel(surface, x, y));
            different += std::abs(expected - actual) > 2;
        }
    }
    REQUIRE(different == 0);
}

TEST_CASE("an effect source without a size still provides a mask", "[effects]")
{
    auto source = make_ptr<item>();
    source->width = source->height = 20;
    auto fill = source->add<rectangle>();
    fill->width = fill->height = 20;
    fill->color = red;
    auto mask = make_ptr<shader_effect_source>();
    mask->source_item = source;
    auto masked = make_effect_for<opacity_mask>(source);
    REQUIRE(SkColorGetA(pixel(render(*masked), 10, 10)) == 0);
    masked->mask_source = mask;
    REQUIRE(pixel(render(*masked), 10, 10) == SK_ColorRED);
    auto effect = make_effect_for<multi_effect>(source);
    effect->mask_source = mask;
    effect->mask_enabled = true;
    REQUIRE(pixel(render(*effect), 10, 10) == SK_ColorRED);
}

TEST_CASE("source live false freezes pixels until scheduled", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->live = false;
    auto first = capture->texture({});
    source->color = blue;
    REQUIRE(capture->texture({}).shares_storage_with(first));
    int completed = 0;
    capture->scheduled_update_completed += [&] { ++completed; };
    capture->schedule_update();
    REQUIRE(pixel(capture->texture({}), 5, 5) == SK_ColorBLUE);
    REQUIRE(completed == 1);
    capture->texture({});
    REQUIRE(completed == 1);
}

TEST_CASE("source rect and texture size crop and resample", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->source_rect = rect{-10, 0, 20, 20};
    capture->texture_size = size{40, 40};
    auto image = capture->texture({});
    REQUIRE(image.width() == 40);
    REQUIRE(SkColorGetA(pixel(image, 5, 5)) == 0);
    REQUIRE(pixel(image, 30, 5) == SK_ColorRED);
    capture->texture_size = size{1e20f, 1e20f};
    REQUIRE_FALSE(capture->texture({}));
}

TEST_CASE("hide source is reference counted and preserves input", "[effects]")
{
    auto source = make_ptr<hit_rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    auto a = make_ptr<shader_effect_source>();
    a->source_item = source;
    a->hide_source = true;
    auto b = make_ptr<shader_effect_source>();
    b->source_item = source;
    b->hide_source = true;
    REQUIRE(SkColorGetA(pixel(render(*source), 5, 5)) == 0);
    REQUIRE(source->find_mouse_target(5, 5) == source.get());
    a = nullptr;
    REQUIRE(SkColorGetA(pixel(render(*source), 5, 5)) == 0);
    b = nullptr;
    REQUIRE(pixel(render(*source), 5, 5) == SK_ColorRED);
}

TEST_CASE("destroying or replacing a captured source releases dependencies",
          "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->hide_source = true;
    REQUIRE(capture->texture({}));
    source = nullptr;
    REQUIRE_FALSE(capture->texture({}));
    auto replacement = make_ptr<rectangle>();
    replacement->width = replacement->height = 20.f;
    capture->source_item = replacement;
    REQUIRE(capture->texture({}));
    capture->source_item = item_ptr{};
    REQUIRE_FALSE(capture->texture({}));
    replacement->color = red;
}

TEST_CASE("captured flickable preserves scroll offset and clipping",
          "[effects]")
{
    auto source = make_ptr<flickable>();
    source->width = source->height = 20.f;
    source->content_width = 80.f;
    source->content_x = 40.f;
    auto child = source->add<rectangle>();
    child->x = 40.f;
    child->width = child->height = 20.f;
    child->color = red;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->source_rect = rect{0, 0, 40, 40};
    auto result = capture->texture({});
    REQUIRE(pixel(result, 5, 5) == SK_ColorRED);
    REQUIRE(SkColorGetA(pixel(result, 25, 5)) == 0);
}

TEST_CASE("capture rejects cycles without recursive rendering", "[effects]")
{
    auto root = make_ptr<item>();
    root->width = root->height = 20.f;
    auto source = root->add<shader_effect_source>();
    source->width = source->height = 20.f;
    source->source_item = root;
    REQUIRE(SkColorGetA(pixel(source->texture({}), 5, 5)) == 0);
}

TEST_CASE("Frozen shader source keeps configuration until scheduled",
          "[effects][frozen-configuration]")
{
    auto source = make_ptr<rectangle>();
    source->width = 40;
    source->height = 20;
    source->color = red;
    auto right = source->add<rectangle>();
    right->x = 20;
    right->width = right->height = 20;
    right->color = blue;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    int completed = 0;
    capture->scheduled_update_completed += [&] { ++completed; };
    auto first = capture->texture({});
    REQUIRE(completed == 1);
    capture->live = false;
    REQUIRE(capture->texture({}).shares_storage_with(first));
    REQUIRE(completed == 1);
    capture->source_rect = rect{20, 0, 20, 20};
    capture->texture_size = size{10, 10};
    REQUIRE(capture->texture({}).shares_storage_with(first));
    REQUIRE(completed == 1);
    capture->schedule_update();
    auto next = capture->texture({});
    REQUIRE(next.width() == 10);
    REQUIRE(next.bounds == rect{20, 0, 20, 20});
    REQUIRE(pixel(next, 5, 5) == SK_ColorBLUE);
    REQUIRE(completed == 2);
    capture->source_rect = rect{-20, 0, 80, 20};
    capture->texture_size = size{80, 20};
    REQUIRE(capture->texture({}).shares_storage_with(next));
    capture->live = true;
    auto resumed = capture->texture({});
    REQUIRE(resumed.width() == 80);
    REQUIRE(SkColorGetA(pixel(resumed, 5, 5)) == 0);
    REQUIRE(pixel(resumed, 25, 5) == SK_ColorRED);
    REQUIRE(completed == 2);
}

TEST_CASE("Frozen shader source delays invalid configuration until refresh",
          "[effects][frozen-configuration]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20;
    source->color = red;
    trackable<shader_effect_source> capture;
    capture->source_item = source;
    capture->live = false;
    auto first = capture->texture({});
    capture->texture_size = size{1e20f, 1e20f};
    REQUIRE(capture->texture({}).shares_storage_with(first));
    capture->schedule_update();
    REQUIRE_FALSE(capture->texture({}));
    capture->texture_size = size{10, 10};
    REQUIRE(capture->texture({}).width() == 10);
}
