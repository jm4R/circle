#include <circle/image.hpp>
#include <private/gfx.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>

namespace circle {

struct image_impl
{
    gfx::context ctx;
    sk_sp<SkImage> cached_snapshot;
    bool needs_reload{true};

    ~image_impl() { gfx::texture_destroy(ctx); }
};

image::image() : impl_{std::make_unique<image_impl>()}
{
    redraw_on(source);
}

image::~image() = default;

void image::invalidate()
{
    impl_->needs_reload = true;
    impl_->cached_snapshot = nullptr;
}

void image::draw(gfx::context ctx)
{
    if (impl_->needs_reload)
        load(ctx);

    if (!ctx.canvas || !impl_->cached_snapshot)
        return;

    const auto& img = impl_->cached_snapshot;
    const auto srcRect = SkRect::MakeWH(img->width(), img->height());
    const auto dstRect = SkRect::MakeWH(width, height);

    SkPaint paint;
    paint.setAntiAlias(true);

    ctx.canvas->save();
    ctx.canvas->translate(render_x(), render_y());
    ctx.canvas->drawImageRect(img.get(), srcRect, dstRect, SkSamplingOptions(),
                              &paint, SkCanvas::kStrict_SrcRectConstraint);
    ctx.canvas->restore();
}

void image::load(gfx::context ctx)
{
    gfx::texture_destroy(impl_->ctx);
    impl_->cached_snapshot = nullptr;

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
    source_width = impl_->cached_snapshot->width();
    source_height = impl_->cached_snapshot->height();
    width = source_width;
    height = source_height;

    impl_->needs_reload = false;
}

} // namespace circle