#include "source_layer.hpp"
#include "render_device.hpp"
#include "texture_backend.hpp"

#include <algorithm>
#include <cmath>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>
#include <vector>

namespace circle::detail {
namespace {
thread_local std::vector<const item*> captures;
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

    auto surface = gfx::make_surface(ctx, static_cast<int>(std::ceil(pw)),
                                     static_cast<int>(std::ceil(ph)));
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
} // namespace circle::detail
