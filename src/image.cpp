#include <circle/image.hpp>
#include <private/gfx.hpp>
#include <private/texture_backend.hpp>

#include <algorithm>
#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSamplingOptions.h>
#include <include/core/SkShader.h>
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
    const auto update = [this] {
        update_painted_size();
        redraw();
    };
    width.value_changed().connect(update);
    height.value_changed().connect(update);
    source_width.value_changed().connect(update);
    source_height.value_changed().connect(update);
    fill_mode.value_changed().connect(update);
    redraw_on(horizontal_alignment, vertical_alignment, smooth);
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
    const float w = *painted_width;
    const float h = *painted_height;
    if (w <= 0 || h <= 0)
    {
        return;
    }
    const float x = horizontal_alignment == align_right     ? *width - w
                    : horizontal_alignment == align_hcenter ? (*width - w) / 2
                                                            : 0;
    const float y = vertical_alignment == align_bottom    ? *height - h
                    : vertical_alignment == align_vcenter ? (*height - h) / 2
                                                          : 0;
    const auto dstRect = SkRect::MakeXYWH(x, y, w, h);

    SkPaint paint;
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    paint.setAntiAlias(true);
    const auto sampling = SkSamplingOptions(*smooth ? SkFilterMode::kLinear
                                                    : SkFilterMode::kNearest);

    if (fill_mode == tile || fill_mode == tile_vertically ||
        fill_mode == tile_horizontally)
    {
        const float sx =
            fill_mode == tile_vertically ? *width / img->width() : 1;
        const float sy =
            fill_mode == tile_horizontally ? *height / img->height() : 1;
        const float tw = img->width() * sx;
        const float th = img->height() * sy;
        const float tx = horizontal_alignment == align_right ? *width - tw
                         : horizontal_alignment == align_hcenter
                             ? (*width - tw) / 2
                             : 0;
        const float ty = vertical_alignment == align_bottom ? *height - th
                         : vertical_alignment == align_vcenter
                             ? (*height - th) / 2
                             : 0;
        auto matrix = SkMatrix::Scale(sx, sy);
        matrix.postTranslate(tx, ty);
        paint.setShader(img->makeShader(SkTileMode::kRepeat,
                                        SkTileMode::kRepeat, sampling, matrix));
        ctx.canvas->drawRect(SkRect::MakeWH(*width, *height), paint);
        return;
    }

    ctx.canvas->drawImageRect(img.get(), srcRect, dstRect, sampling, &paint,
                              SkCanvas::kStrict_SrcRectConstraint);
}

void image::update_painted_size()
{
    float w = std::max(0.f, *width);
    float h = std::max(0.f, *height);
    if (*source_width <= 0 || *source_height <= 0)
    {
        w = h = 0;
    }
    else if (fill_mode == preserve_aspect_fit ||
             fill_mode == preserve_aspect_crop)
    {
        const float sx = w / *source_width;
        const float sy = h / *source_height;
        const float scale = fill_mode == preserve_aspect_fit ? std::min(sx, sy)
                                                             : std::max(sx, sy);
        w = *source_width * scale;
        h = *source_height * scale;
    }
    else if (fill_mode == pad)
    {
        w = *source_width;
        h = *source_height;
    }
    painted_width_ = w;
    painted_height_ = h;
}

void image::load(gfx::context ctx)
{
    gfx::texture_destroy(impl_->ctx);
    impl_->cached_snapshot = nullptr;
    source_width_ = source_height_ = 0.f;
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
    source_width_ = impl_->cached_snapshot->width();
    source_height_ = impl_->cached_snapshot->height();
    implicit_width = source_width;
    implicit_height = source_height;

    impl_->needs_reload = false;
}

} // namespace circle
