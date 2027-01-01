#include <circle/image.hpp>

#include <circle/diagnostics.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <private/gfx.hpp>
#include <private/implicit_size_binding.hpp>
#include <private/texture_backend.hpp>

#include "private/image_decode.hpp"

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
    sk_sp<SkImage> cached_snapshot;
    std::string cached_source;
    bool needs_reload{true};
    bool too_large{};
    bool width_explicit{};
    bool height_explicit{};
    bool destroying{};
    task_handle task;
    // Bumped by every source change so stale asynchronous results are ignored.
    std::uint64_t generation{};
};

namespace {

runtime* owner_runtime(image& value)
{
    if (auto* owner = value.scene())
    {
        return &owner->runtime_service();
    }
    return runtime::current();
}

} // namespace

image::image() : impl_{std::make_unique<image_impl>()}
{
    const auto constrain = [this](bool& axis) {
        if (!impl_->destroying)
        {
            axis = true;
            if (fill_mode == preserve_aspect_fit)
            {
                set_polish_needed();
            }
        }
    };
    width = std::make_unique<detail::implicit_size_binding>(
        BIND_EQ(implicit_width),
        [this, constrain] { constrain(impl_->width_explicit); });
    height = std::make_unique<detail::implicit_size_binding>(
        BIND_EQ(implicit_height),
        [this, constrain] { constrain(impl_->height_explicit); });

    const auto update = [this] {
        update_painted_size();
        redraw();
    };
    const auto resize = [this](bool explicit_axis) {
        update_painted_size();
        if (fill_mode == preserve_aspect_fit && explicit_axis &&
            impl_->width_explicit != impl_->height_explicit)
        {
            set_polish_needed();
        }
        else
        {
            redraw();
        }
    };
    width.value_changed().connect(
        [this, resize] { resize(impl_->width_explicit); });
    height.value_changed().connect(
        [this, resize] { resize(impl_->height_explicit); });
    source_width.value_changed().connect(update);
    source_height.value_changed().connect(update);
    fill_mode.value_changed().connect([this] {
        update_painted_size();
        set_polish_needed();
    });
    redraw_on(horizontal_alignment, vertical_alignment, smooth);
    source.value_changed().connect([this] {
        impl_->task.cancel();
        ++impl_->generation;
        impl_->needs_reload = true;
        impl_->cached_snapshot = nullptr;
        impl_->cached_source.clear();
        if (source->empty())
        {
            impl_->needs_reload = false;
            publish_loaded();
        }
        else if (asynchronous)
        {
            start_loading();
        }
        else
        {
            set_polish_needed();
        }
    });
}

image::~image()
{
    impl_->destroying = true;
    width.detach();
    height.detach();
    impl_->task.cancel();
}

void image::polish()
{
    if (impl_->needs_reload)
    {
        load({});
    }
    else
    {
        update_implicit_size();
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

    // As in Qt Quick, crop and pad stay within the item even without clip.
    const bool crop = fill_mode == preserve_aspect_crop || fill_mode == pad;
    SkAutoCanvasRestore restore(ctx.canvas, crop);
    if (crop)
    {
        ctx.canvas->clipRect(SkRect::MakeWH(*width, *height));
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
    painted_width.set(w);
    painted_height.set(h);
}

void image::update_implicit_size()
{
    const unit natural_width = *source_width;
    const unit natural_height = *source_height;
    unit w = natural_width;
    unit h = natural_height;
    if (fill_mode == preserve_aspect_fit && w > 0 && h > 0)
    {
        if (impl_->width_explicit && !impl_->height_explicit)
        {
            h = std::max(0.f, *width) * natural_height / natural_width;
        }
        if (impl_->height_explicit && !impl_->width_explicit)
        {
            w = std::max(0.f, *height) * natural_width / natural_height;
        }
    }
    implicit_width = w;
    implicit_height = h;
}

void image::load(gfx::context)
{
    if (asynchronous && !source->empty())
    {
        if (!impl_->task.pending())
        {
            start_loading();
        }
        return;
    }
    impl_->cached_snapshot = nullptr;
    impl_->needs_reload = false;
    const auto& path = *source;
    if (path.empty())
    {
        publish_loaded();
        return;
    }
    auto* services = owner_runtime(*this);
    if (cache && services)
    {
        impl_->cached_snapshot =
            detail::image_cache_access::find(services->images(), path);
    }
    if (!impl_->cached_snapshot)
    {
        auto decoded = detail::decode_image_file(
            path, detail::image_allocation_limit(services));
        impl_->cached_snapshot = std::move(decoded.image);
        impl_->too_large = decoded.too_large;
        if (cache && services)
        {
            detail::image_cache_access::insert(services->images(), path,
                                               impl_->cached_snapshot);
        }
    }
    impl_->cached_source = path;
    publish_loaded();
}

void image::start_loading()
{
    impl_->needs_reload = false;
    impl_->cached_snapshot = nullptr;
    auto* services = owner_runtime(*this);
    const auto path = *source;
    if (!services)
    {
        impl_->needs_reload = true;
        set_polish_needed();
        return;
    }
    if (cache)
    {
        if (auto hit =
                detail::image_cache_access::find(services->images(), path))
        {
            impl_->cached_snapshot = std::move(hit);
            impl_->cached_source = path;
            publish_loaded();
            return;
        }
    }
    status.set(loading);
    progress.set(0);
    source_height.set(0.f);
    source_width.set(0.f);
    implicit_width = implicit_height = 0.f;
    auto decoded = std::make_shared<detail::decoded_image>();
    const auto generation = impl_->generation;
    const bool store = *cache;
    impl_->task = services->run_in_background(
        [decoded, path, limit = detail::image_allocation_limit(services)](
            const task_cancellation& cancellation) {
            if (!cancellation.requested())
            {
                *decoded = detail::decode_image_file(path, limit);
            }
        },
        [self = item::tracking_from(this), decoded, path, generation, store,
         services]() mutable {
            auto* target = static_cast<image*>(self.get());
            if (!target || target->impl_->generation != generation)
            {
                return;
            }
            if (store)
            {
                detail::image_cache_access::insert(services->images(), path,
                                                   decoded->image);
            }
            target->impl_->cached_snapshot = std::move(decoded->image);
            target->impl_->too_large = decoded->too_large;
            target->impl_->cached_source = path;
            target->publish_loaded();
        });
}

void image::publish_loaded()
{
    const auto& loaded = impl_->cached_snapshot;
    if (!loaded)
    {
        source_height.set(0.f);
        source_width.set(0.f);
        implicit_width = implicit_height = 0.f;
        progress.set(0);
        if (source->empty())
        {
            status.set(null);
        }
        else
        {
            status.set(error);
            report_diagnostic(
                {diagnostic_category::resources,
                 "Image: " + detail::image_failure(*source, impl_->too_large)});
        }
        redraw();
        return;
    }
    source_width.set(static_cast<unit>(loaded->width()));
    source_height.set(static_cast<unit>(loaded->height()));
    update_implicit_size();
    progress.set(1);
    status.set(ready);
    redraw();
}

} // namespace circle
