#include "icon_image.hpp"

#include "image_decode.hpp"

#include <circle/diagnostics.hpp>
#include <circle/runtime.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <include/core/SkBlendMode.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSamplingOptions.h>
#include <include/core/SkStream.h>
#include <string_view>

#ifdef CIRCLE_SVG
#    include <modules/svg/include/SkSVGDOM.h>
#    include <modules/svg/include/SkSVGSVG.h>
#else
class SkSVGDOM : public SkRefCnt
{
};
#endif

namespace circle::detail {
namespace {

bool has_svg_extension(const std::string& path)
{
    constexpr std::string_view extension = ".svg";
    if (path.size() < extension.size())
    {
        return false;
    }
    return std::equal(extension.begin(), extension.end(),
                      path.end() - extension.size(), [](char lhs, char rhs) {
                          return lhs ==
                                 std::tolower(static_cast<unsigned char>(rhs));
                      });
}

#ifdef CIRCLE_SVG
sk_sp<SkSVGDOM> load_svg(const std::string& path, size& natural_size)
{
    auto stream = SkStream::MakeFromFile(path.c_str());
    if (!stream)
    {
        return nullptr;
    }
    auto document = SkSVGDOM::MakeFromStream(*stream);
    if (!document || !document->getRoot())
    {
        return nullptr;
    }
    SkSize intrinsic = document->containerSize();
    if (intrinsic.isEmpty())
    {
        // Relative or missing width/height resolve against the viewBox.
        const auto& view_box = document->getRoot()->getViewBox();
        if (!view_box.has_value() || view_box->isEmpty())
        {
            return nullptr;
        }
        intrinsic = SkSize::Make(view_box->width(), view_box->height());
        document->setContainerSize(intrinsic);
    }
    natural_size = {intrinsic.width(), intrinsic.height()};
    return document;
}
#endif

} // namespace

icon_image::icon_image() = default;
icon_image::~icon_image() = default;

void icon_image::load(const std::string& source, bool cache, runtime* services)
{
    if (source == source_ && cache == cache_)
    {
        return;
    }
    source_ = source;
    cache_ = cache;
    raster_ = nullptr;
    vector_ = nullptr;
    natural_size_ = {};
    if (source.empty())
    {
        return;
    }
    bool too_large = false;
    if (has_svg_extension(source))
    {
#ifdef CIRCLE_SVG
        vector_ = load_svg(source, natural_size_);
#endif
    }
    else
    {
        if (cache && services)
        {
            raster_ = image_cache_access::find(services->images(), source);
        }
        if (!raster_)
        {
            auto decoded =
                decode_image_file(source, image_allocation_limit(services));
            raster_ = std::move(decoded.image);
            too_large = decoded.too_large;
            if (cache && services)
            {
                image_cache_access::insert(services->images(), source, raster_);
            }
        }
        if (raster_)
        {
            natural_size_ = {static_cast<unit>(raster_->width()),
                             static_cast<unit>(raster_->height())};
        }
    }
    if (empty())
    {
        report_diagnostic({diagnostic_category::resources,
                           "IconImage: " + image_failure(source, too_large)});
    }
}

bool icon_image::empty() const
{
    return !raster_ && !vector_;
}

size icon_image::fitted_size(int max_width, int max_height) const
{
    if (empty())
    {
        return {};
    }
    const unit width_scale =
        max_width > 0 ? static_cast<unit>(max_width) / natural_size_.width
                      : unit{0};
    const unit height_scale =
        max_height > 0 ? static_cast<unit>(max_height) / natural_size_.height
                       : unit{0};
    if (vector_ && max_width > 0 && max_height > 0)
    {
        return {static_cast<unit>(max_width), static_cast<unit>(max_height)};
    }
    unit scale = 1;
    if (width_scale > 0 && height_scale > 0)
    {
        scale = std::min(width_scale, height_scale);
    }
    else if (width_scale > 0 || height_scale > 0)
    {
        scale = std::max(width_scale, height_scale);
    }
    if (raster_)
    {
        scale = std::min(scale, unit{1});
    }
    return {std::round(natural_size_.width * scale),
            std::round(natural_size_.height * scale)};
}

void icon_image::draw(gfx::context ctx, rect bounds, color tint) const
{
    if (!ctx.canvas || empty() || bounds.empty())
    {
        return;
    }
    const unit scale = std::min(bounds.width / natural_size_.width,
                                bounds.height / natural_size_.height);
    const unit painted_width = natural_size_.width * scale;
    const unit painted_height = natural_size_.height * scale;
    const auto target =
        SkRect::MakeXYWH(bounds.x + (bounds.width - painted_width) / 2,
                         bounds.y + (bounds.height - painted_height) / 2,
                         painted_width, painted_height);
    auto* canvas = ctx.canvas;
    SkPaint layer_paint;
    layer_paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    canvas->saveLayer(&target, &layer_paint);
    if (raster_)
    {
        SkPaint paint;
        paint.setAntiAlias(true);
        canvas->drawImageRect(
            raster_.get(), SkRect::MakeWH(raster_->width(), raster_->height()),
            target, SkSamplingOptions(SkFilterMode::kLinear), &paint,
            SkCanvas::kStrict_SrcRectConstraint);
    }
#ifdef CIRCLE_SVG
    else
    {
        SkAutoCanvasRestore restore(canvas, true);
        canvas->translate(target.x(), target.y());
        canvas->scale(scale, scale);
        vector_->render(canvas);
    }
#endif
    if (!tint.is_transparent())
    {
        SkPaint paint;
        paint.setColor(SkColorSetARGB(tint.a, tint.r, tint.g, tint.b));
        paint.setBlendMode(SkBlendMode::kSrcIn);
        canvas->drawRect(target, paint);
    }
    canvas->restore();
}

} // namespace circle::detail
