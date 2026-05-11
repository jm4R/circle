#include <circle/image.hpp>
#include <private/circle_sdl.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>

namespace circle {

struct image_impl
{
    sdl::context ctx;
    sk_sp<SkImage> cached_snapshot;
    bool needs_reload{true};
    unit original_width{};
    unit original_height{};

    ~image_impl() { sdl::texture_destroy(ctx); }
};

image::image() : impl_{std::make_unique<image_impl>()}
{
    redraw_on(source);

    auto on_constraint_change = [this] {
        apply_size_constraints();
        redraw();
    };
    source_width.value_changed() += on_constraint_change;
    source_height.value_changed() += on_constraint_change;
}

image::~image() = default;

void image::invalidate()
{
    impl_->needs_reload = true;
    impl_->cached_snapshot = nullptr;
}

void image::draw(sdl::context ctx)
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

void image::apply_size_constraints()
{
    const auto sw = *source_width;
    const auto sh = *source_height;
    width =
        (sw > 0) ? std::min(sw, impl_->original_width) : impl_->original_width;
    height = (sh > 0) ? std::min(sh, impl_->original_height)
                      : impl_->original_height;
}

void image::load(sdl::context ctx)
{
    sdl::texture_destroy(impl_->ctx);
    impl_->cached_snapshot = nullptr;

    if (source.get().empty())
    {
        impl_->needs_reload = false;
        return;
    }

    sdl::image_init(impl_->ctx, ctx, source.get().c_str());
    if (!impl_->ctx.surface)
    {
        impl_->needs_reload = false;
        return;
    }

    impl_->cached_snapshot = impl_->ctx.surface->makeImageSnapshot();
    impl_->original_width = impl_->cached_snapshot->width();
    impl_->original_height = impl_->cached_snapshot->height();
    apply_size_constraints();

    impl_->needs_reload = false;
}

} // namespace circle