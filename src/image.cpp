#include <circle/image.hpp>
#include <private/gfx.hpp>
#include <private/texture_backend.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>

namespace circle {

struct image_impl
{
    gfx::context ctx;
    sk_sp<SkImage> cached_snapshot;
    std::string cached_source;
    bool needs_reload{true};

    ~image_impl() { gfx::texture_destroy(ctx); }
};

image::image() : impl_{std::make_unique<image_impl>()}
{
    source.value_changed().connect([this] {
        impl_->needs_reload = true;
        impl_->cached_snapshot = nullptr;
        impl_->cached_source.clear();
        set_polish_needed();
    });
}

image::~image() = default;

void image::polish()
{
    if (impl_->needs_reload)
    {
        load({});
    }
}

void image::invalidate()
{
    // Geometry changes do not invalidate decoded image content.
}

gfx::texture image::texture(gfx::context ctx)
{
    if (layer.enabled)
    {
        return item::texture(ctx);
    }
    if (impl_->needs_reload)
    {
        load(ctx);
    }
    return gfx::texture_access::make(impl_->cached_snapshot,
                                     {0, 0, *width, *height});
}

void image::draw(gfx::context ctx)
{
    if (impl_->needs_reload)
    {
        load(ctx);
    }

    if (!ctx.canvas || !impl_->cached_snapshot)
    {
        return;
    }

    const auto& img = impl_->cached_snapshot;
    const auto srcRect = SkRect::MakeWH(img->width(), img->height());
    const auto dstRect = SkRect::MakeWH(width, height);

    SkPaint paint;
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    paint.setAntiAlias(true);

    ctx.canvas->drawImageRect(img.get(), srcRect, dstRect, SkSamplingOptions(),
                              &paint, SkCanvas::kStrict_SrcRectConstraint);
}

void image::load(gfx::context ctx)
{
    gfx::texture_destroy(impl_->ctx);
    impl_->cached_snapshot = nullptr;
    source_width = source_height = 0.f;
    implicit_width = implicit_height = 0.f;

    if (source.get().empty())
    {
        impl_->needs_reload = false;
        return;
    }

    gfx::image_init(impl_->ctx, ctx, source.get().c_str());
    if (!impl_->ctx.surface)
    {
        impl_->needs_reload = false;
        return;
    }

    impl_->cached_snapshot = impl_->ctx.surface->makeImageSnapshot();
    if (!impl_->cached_snapshot)
    {
        impl_->needs_reload = false;
        return;
    }
    impl_->cached_source = source.get();
    source_width = impl_->cached_snapshot->width();
    source_height = impl_->cached_snapshot->height();
    implicit_width = source_width;
    implicit_height = source_height;

    impl_->needs_reload = false;
}

} // namespace circle
