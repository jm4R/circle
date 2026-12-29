#include "source_layer.hpp"
#include "layout_allocation.hpp"
#include "render_device.hpp"
#include "texture_backend.hpp"

#include <algorithm>
#include <cmath>
#include <include/core/SkCanvas.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>
#include <vector>

namespace circle::detail {
namespace {
thread_local std::vector<const item*> captures;
}

int pixel_count(float length, float device_pixel_ratio)
{
    return static_cast<int>(ceil_to_pixel(length * device_pixel_ratio));
}

rect pixel_aligned(rect area, float device_pixel_ratio)
{
    if (!std::isfinite(device_pixel_ratio) || device_pixel_ratio <= 0)
    {
        return area;
    }
    const float ratio = device_pixel_ratio;
    const float left = -ceil_to_pixel(-area.x * ratio);
    const float top = -ceil_to_pixel(-area.y * ratio);
    const float right = ceil_to_pixel((area.x + area.width) * ratio);
    const float bottom = ceil_to_pixel((area.y + area.height) * ratio);
    return {left / ratio, top / ratio, (right - left) / ratio,
            (bottom - top) / ratio};
}

gfx::texture cover_item(gfx::texture texture, size item_size,
                        float device_pixel_ratio)
{
    const rect covered = pixel_aligned(
        {0, 0, item_size.width, item_size.height}, device_pixel_ratio);
    const bool pixel_exact =
        texture &&
        texture.width() == std::round(covered.width * device_pixel_ratio) &&
        texture.height() == std::round(covered.height * device_pixel_ratio);
    texture.bounds =
        pixel_exact ? covered : rect{0, 0, item_size.width, item_size.height};
    return texture;
}

rect stretched(const gfx::texture& texture, const item& source, rect target)
{
    if (*source.width <= 0 || *source.height <= 0)
    {
        return target;
    }
    rect result = scaled(texture.bounds, target.width / *source.width,
                         target.height / *source.height);
    result.x += target.x;
    result.y += target.y;
    return result;
}

void source_layer::clear()
{
    source_ = nullptr;
    texture_ = {};
    requested_ = true;
}

gfx::texture source_layer::get(item& source, gfx::context ctx, rect area,
                               size resolution, bool live, bool recursive,
                               bool preserve_frozen_texture)
{
    if (gfx::texture_access::device(texture_) != ctx.device)
    {
        clear();
    }
    if (capturing_)
    {
        return recursive ? texture_ : gfx::texture{};
    }
    if (std::find(captures.begin(), captures.end(), &source) != captures.end())
    {
        return {};
    }

    source.polish_tree();
    if (area == rect{})
    {
        area = {0, 0, *source.width, *source.height};
        if (resolution.width <= 0 && resolution.height <= 0)
        {
            // Qt stretches the item over the rounded up texture instead, which
            // moves glyphs and blurs edges.
            area = pixel_aligned(area, ctx.device_pixel_ratio);
        }
    }
    const float dpr = ctx.device_pixel_ratio;
    if (!std::isfinite(dpr) || dpr <= 0)
    {
        return {};
    }
    if (preserve_frozen_texture && !live && !requested_ && texture_ &&
        source_.get() == &source && pixel_ratio_ == dpr)
    {
        return texture_;
    }
    const float pw = resolution.width > 0 ? resolution.width : area.width * dpr;
    const float ph =
        resolution.height > 0 ? resolution.height : area.height * dpr;
    // Bound both dimensions and total allocation before converting to integers.
    if (area.empty() || !std::isfinite(area.x) || !std::isfinite(area.y) ||
        !std::isfinite(area.width) || !std::isfinite(area.height) ||
        !std::isfinite(pw) || !std::isfinite(ph) || pw <= 0 || ph <= 0 ||
        pw > 16384 || ph > 16384 || std::ceil(pw) * std::ceil(ph) > 16777216)
    {
        clear();
        return {};
    }
    const bool configuration_changed =
        source_.get() != &source || !(texture_.bounds == area) ||
        !(resolution_ == resolution) || pixel_ratio_ != dpr;
    if (!configuration_changed && !requested_ && texture_ &&
        (!live || revision_ == source.content_revision()))
    {
        return texture_;
    }

    auto surface = gfx::make_surface(ctx, std::max(1, pixel_count(pw, 1)),
                                     std::max(1, pixel_count(ph, 1)));
    if (!surface)
    {
        return {};
    }

    struct guard
    {
        bool& active;
        guard(bool& flag, const item* source) : active(flag)
        {
            active = true;
            captures.push_back(source);
        }
        ~guard()
        {
            captures.pop_back();
            active = false;
        }
    } capture_guard(capturing_, &source);

    source_ = item::tracking_from(&source);
    requested_ = false;
    auto* canvas = surface->getCanvas();
    canvas->clear(SK_ColorTRANSPARENT);
    canvas->scale(surface->width() / area.width,
                  surface->height() / area.height);
    canvas->translate(-area.x, -area.y);
    ctx.canvas = canvas;
    ctx.surface = surface.get();
    ctx.texture = nullptr;
    ctx.opacity = 1.0f;
    const auto before = source.content_revision();
    source.render_source(ctx);
    texture_ = gfx::texture_access::make(surface->makeImageSnapshot(), area,
                                         ctx.device);
    resolution_ = resolution;
    pixel_ratio_ = dpr;
    // Lazy image loading can invalidate during capture; refresh next time.
    revision_ = before;
    return texture_;
}

void draw_texture(gfx::context ctx, const gfx::texture& texture,
                  rect destination, bool smooth)
{
    if (!texture || !ctx.canvas || destination.empty())
    {
        return;
    }
    SkPaint paint;
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    ctx.canvas->drawImageRect(
        gfx::texture_access::image(texture),
        SkRect::MakeXYWH(destination.x, destination.y, destination.width,
                         destination.height),
        SkSamplingOptions(smooth ? SkFilterMode::kLinear
                                 : SkFilterMode::kNearest),
        &paint);
}

void snap_origin_to_pixel(SkCanvas& canvas, float device_pixel_ratio)
{
    SkMatrix matrix = canvas.getTotalMatrix();
    const auto unscaled = [&](float scale) {
        return std::abs(scale - device_pixel_ratio) < 1e-4f;
    };
    if (!matrix.isScaleTranslate() || !unscaled(matrix.getScaleX()) ||
        !unscaled(matrix.getScaleY()))
    {
        return;
    }
    matrix.setTranslateX(std::round(matrix.getTranslateX()));
    matrix.setTranslateY(std::round(matrix.getTranslateY()));
    canvas.setMatrix(matrix);
}

void draw_effect(gfx::context ctx, const gfx::texture& output, rect area)
{
    if (!ctx.canvas)
    {
        return;
    }
    SkAutoCanvasRestore restore(ctx.canvas, true);
    snap_origin_to_pixel(*ctx.canvas, ctx.device_pixel_ratio);
    draw_texture(ctx, output, area, true);
}
} // namespace circle::detail
