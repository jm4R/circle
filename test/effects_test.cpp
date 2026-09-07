#include <catch2/catch.hpp>
#include <circle/flickable.hpp>
#include <circle/rectangle.hpp>
#include <circle/shader_effect_source.hpp>
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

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
    REQUIRE(surface->readPixels(SkImageInfo::MakeN32Premul(1, 1), &result,
                                sizeof(result), x, y));
    return result;
}
SkColor pixel(const gfx::texture& texture, int x, int y)
{
    REQUIRE(texture);
    SkColor result{};
    REQUIRE(texture.image->readPixels(nullptr, SkImageInfo::MakeN32Premul(1, 1),
                                      &result, sizeof(result), x, y));
    return result;
}
class hit_rectangle : public rectangle
{
public:
    bool is_mouse_target() const override { return true; }
};
} // namespace

TEST_CASE("layer applies opacity once to overlapping children", "[effects]")
{
    item root;
    root.width = root.height = 50.f;
    root.opacity = .5f;
    auto a = root.add<rectangle>();
    a->width = a->height = 30.f;
    a->color = red;
    auto b = root.add<rectangle>();
    b->x = 10.f;
    b->width = b->height = 30.f;
    b->color = blue;
    REQUIRE(SkColorGetA(pixel(render(root), 15, 15)) > 180);
    root.layer.enabled = true;
    REQUIRE(SkColorGetA(pixel(render(root), 15, 15)) == 128);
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
    shader_effect_source capture;
    capture.source_item = source;
    auto texture = capture.texture({});
    REQUIRE(pixel(texture, 20, 20) == SK_ColorRED);
    REQUIRE(SkColorGetR(pixel(texture, 5, 5)) > 100);
    child->visible = false;
    REQUIRE(pixel(capture.texture({}), 5, 5) == SK_ColorRED);
}

TEST_CASE("layer shares unchanged pixels and invalidates for descendants",
          "[effects]")
{
    item root;
    root.width = root.height = 30.f;
    root.layer.enabled = true;
    auto child = root.add<rectangle>();
    child->width = child->height = 30.f;
    child->color = red;
    auto first = root.texture({});
    REQUIRE(root.texture({}).image == first.image);
    child->color = blue;
    auto second = root.texture({});
    REQUIRE(second.image != first.image);
    REQUIRE(pixel(second, 5, 5) == SK_ColorBLUE);
    auto extra = make_ptr<rectangle>();
    extra->width = extra->height = 30.f;
    extra->color = green;
    root.add(extra);
    REQUIRE(pixel(root.texture({}), 5, 5) == SK_ColorGREEN);
    extra = nullptr;
    REQUIRE(pixel(root.texture({}), 5, 5) == SK_ColorBLUE);
}

TEST_CASE("source live false freezes pixels until scheduled", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    shader_effect_source capture;
    capture.source_item = source;
    capture.live = false;
    auto first = capture.texture({});
    source->color = blue;
    REQUIRE(capture.texture({}).image == first.image);
    int completed = 0;
    capture.scheduled_update_completed += [&] { ++completed; };
    capture.schedule_update();
    REQUIRE(pixel(capture.texture({}), 5, 5) == SK_ColorBLUE);
    REQUIRE(completed == 1);
    capture.texture({});
    REQUIRE(completed == 1);
}

TEST_CASE("source rect and texture size crop and resample", "[effects]")
{
    auto source = make_ptr<rectangle>();
    source->width = source->height = 20.f;
    source->color = red;
    shader_effect_source capture;
    capture.source_item = source;
    capture.source_rect = rect{-10, 0, 20, 20};
    capture.texture_size = size{40, 40};
    auto image = capture.texture({});
    REQUIRE(image.image->width() == 40);
    REQUIRE(SkColorGetA(pixel(image, 5, 5)) == 0);
    REQUIRE(pixel(image, 30, 5) == SK_ColorRED);
    capture.texture_size = size{1e20f, 1e20f};
    REQUIRE_FALSE(capture.texture({}));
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
    shader_effect_source capture;
    capture.source_item = source;
    capture.hide_source = true;
    REQUIRE(capture.texture({}));
    source = nullptr;
    REQUIRE_FALSE(capture.texture({}));
    auto replacement = make_ptr<rectangle>();
    replacement->width = replacement->height = 20.f;
    capture.source_item = replacement;
    REQUIRE(capture.texture({}));
    capture.source_item = item_ptr{};
    REQUIRE_FALSE(capture.texture({}));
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
    shader_effect_source capture;
    capture.source_item = source;
    capture.source_rect = rect{0, 0, 40, 40};
    auto result = capture.texture({});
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
