#include <circle/border_image.hpp>
#include <circle/diagnostics.hpp>

#include <include/codec/SkCodec.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkData.h>
#include <include/core/SkImage.h>
#include <include/core/SkMatrix.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSamplingOptions.h>
#include <include/core/SkShader.h>
#include <include/core/SkSurface.h>
#include <include/core/SkTileMode.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace circle {

struct border_image_impl
{
    sk_sp<SkImage> cached_snapshot;
    std::string cached_source;
    bool needs_reload{true};
};

namespace {

using tile_mode_t = border_image::tile_mode_t;

sk_sp<SkImage> load_image(const std::string& path)
{
    const sk_sp<SkData> data = SkData::MakeFromFileName(path.c_str());
    const std::unique_ptr<SkCodec> codec =
        data ? SkCodec::MakeFromData(data) : nullptr;
    if (!codec)
    {
        return nullptr;
    }
    const auto info = codec->getInfo()
                          .makeColorType(kN32_SkColorType)
                          .makeAlphaType(kPremul_SkAlphaType);
    const sk_sp<SkSurface> surface = SkSurfaces::Raster(info);
    SkPixmap pixmap;
    if (!surface || !surface->peekPixels(&pixmap))
    {
        return nullptr;
    }
    codec->getPixels(pixmap);
    return surface->makeImageSnapshot();
}

// Destination length, in local units, of one nine-slice tile along an axis
// where `mode` applies. `stretch` collapses to a single tile spanning the
// whole available length; `repeat` keeps the source's natural pixel length;
// `round` shrinks it so a whole number of tiles exactly fill `available`.
float tile_length(tile_mode_t mode, float natural, float available)
{
    if (mode == tile_mode_t::stretch || natural <= 0)
    {
        return available;
    }
    if (mode == tile_mode_t::repeat)
    {
        return natural;
    }
    const auto count = std::max(1.f, std::ceil(available / natural));
    return available / count;
}

SkTileMode sk_tile_mode(tile_mode_t mode)
{
    return mode == tile_mode_t::stretch ? SkTileMode::kClamp
                                        : SkTileMode::kRepeat;
}

// Draws one nine-slice cell. A cell whose both axes stretch is a plain scaled
// blit; otherwise it is tiled along the non-stretch axis/axes via a shader,
// clipped to `dst` (a `round`-mode tile fits exactly, a `repeat`-mode one may
// be cut off at the boundary, matching CSS border-image-repeat).
void draw_cell(SkCanvas& canvas, const SkImage& image, SkRect src, SkRect dst,
               tile_mode_t mode_x, tile_mode_t mode_y,
               const SkSamplingOptions& sampling, const SkPaint& paint)
{
    if (src.width() <= 0 || src.height() <= 0 || dst.width() <= 0 ||
        dst.height() <= 0)
    {
        return;
    }

    if (mode_x == tile_mode_t::stretch && mode_y == tile_mode_t::stretch)
    {
        canvas.drawImageRect(&image, src, dst, sampling, &paint,
                             SkCanvas::kStrict_SrcRectConstraint);
        return;
    }

    const auto subset = image.makeSubset(
        nullptr,
        SkIRect::MakeXYWH(static_cast<int>(src.x()), static_cast<int>(src.y()),
                          static_cast<int>(src.width()),
                          static_cast<int>(src.height())),
        {});
    if (!subset)
    {
        canvas.drawImageRect(&image, src, dst, sampling, &paint,
                             SkCanvas::kStrict_SrcRectConstraint);
        return;
    }

    const auto tile_w = tile_length(mode_x, src.width(), dst.width());
    const auto tile_h = tile_length(mode_y, src.height(), dst.height());
    const auto local_matrix = SkMatrix::ScaleTranslate(
        tile_w / src.width(), tile_h / src.height(), dst.x(), dst.y());

    const auto shader = subset->makeShader(
        sk_tile_mode(mode_x), sk_tile_mode(mode_y), sampling, local_matrix);
    if (!shader)
    {
        canvas.drawImageRect(&image, src, dst, sampling, &paint,
                             SkCanvas::kStrict_SrcRectConstraint);
        return;
    }

    auto cell_paint = paint;
    cell_paint.setShader(shader);

    canvas.save();
    canvas.clipRect(dst);
    canvas.drawPaint(cell_paint);
    canvas.restore();
}

} // namespace

border_image::border_image() : impl_{std::make_unique<border_image_impl>()}
{
    source.value_changed().connect([this] {
        impl_->needs_reload = true;
        impl_->cached_snapshot = nullptr;
        impl_->cached_source.clear();
        set_polish_needed();
    });
    redraw_on(border_left, border_top, border_right, border_bottom,
              horizontal_tile_mode, vertical_tile_mode, smooth);
}

border_image::~border_image() = default;

void border_image::polish()
{
    if (impl_->needs_reload)
    {
        load();
    }
}

void border_image::invalidate()
{
    // Geometry changes do not invalidate decoded image content.
}

void border_image::draw(gfx::context ctx)
{
    if (impl_->needs_reload)
    {
        load();
    }

    if (!ctx.canvas || !impl_->cached_snapshot || width <= 0 || height <= 0)
    {
        return;
    }

    const auto& img = *impl_->cached_snapshot;
    const auto sw = static_cast<float>(img.width());
    const auto sh = static_cast<float>(img.height());

    // Clamp borders to the source size, scaling both sides down
    // proportionally if they would otherwise overlap (matches CSS
    // border-image-slice / SkCanvas::Lattice clamping).
    auto bl = static_cast<float>(std::max(0, *border_left));
    auto br = static_cast<float>(std::max(0, *border_right));
    auto bt = static_cast<float>(std::max(0, *border_top));
    auto bb = static_cast<float>(std::max(0, *border_bottom));
    if (const auto sum = bl + br; sum > sw && sum > 0)
    {
        const auto f = sw / sum;
        bl *= f;
        br *= f;
    }
    if (const auto sum = bt + bb; sum > sh && sum > 0)
    {
        const auto f = sh / sum;
        bt *= f;
        bb *= f;
    }

    const auto dw = static_cast<float>(width);
    const auto dh = static_cast<float>(height);

    // The destination border thickness matches the source border, in
    // pixels, unless the item is too small to hold it, in which case both
    // sides scale down proportionally to fit (same rule as the corner-size
    // clamp `SkCanvas::Lattice` documents).
    const auto scale_x = (bl + br > 0) ? std::min(1.f, dw / (bl + br)) : 1.f;
    const auto scale_y = (bt + bb > 0) ? std::min(1.f, dh / (bt + bb)) : 1.f;
    const auto dbl = bl * scale_x;
    const auto dbr = br * scale_x;
    const auto dbt = bt * scale_y;
    const auto dbb = bb * scale_y;

    const auto sx = std::array{0.f, bl, sw - br};
    const auto sxw = std::array{bl, sw - bl - br, br};
    const auto sy = std::array{0.f, bt, sh - bb};
    const auto syh = std::array{bt, sh - bt - bb, bb};

    const auto dx = std::array{0.f, dbl, dw - dbr};
    const auto dxw = std::array{dbl, dw - dbl - dbr, dbr};
    const auto dy = std::array{0.f, dbt, dh - dbb};
    const auto dyh = std::array{dbt, dh - dbt - dbb, dbb};

    auto paint = SkPaint{};
    paint.setAlphaf(gfx::clamp_opacity(ctx.opacity));
    paint.setAntiAlias(true);

    const auto hmode = *horizontal_tile_mode;
    const auto vmode = *vertical_tile_mode;
    const auto filter =
        *smooth ? SkFilterMode::kLinear : SkFilterMode::kNearest;
    const auto sampling = SkSamplingOptions(filter);

    // Let Skia handle the common all-stretch case in one lattice operation.
    // An empty center is not a valid drawImageNine input, so keep the general
    // per-cell path for touching/overlapping source borders.
    if (hmode == tile_mode_t::stretch && vmode == tile_mode_t::stretch &&
        bl + br < sw && bt + bb < sh)
    {
        const auto center = SkIRect::MakeLTRB(
            static_cast<int>(bl), static_cast<int>(bt),
            static_cast<int>(sw - br), static_cast<int>(sh - bb));
        ctx.canvas->drawImageNine(&img, center, SkRect::MakeWH(dw, dh), filter,
                                  &paint);
        return;
    }

    // Column/row 1 is the middle band, which is where a given axis'
    // tile mode actually applies (top/bottom edges and the center tile
    // along x per `hmode`; left/right edges and the center tile along y
    // per `vmode`); every other cell only ever stretches along that axis.
    for (int row = 0; row < 3; ++row)
    {
        for (int col = 0; col < 3; ++col)
        {
            const auto src =
                SkRect::MakeXYWH(sx[col], sy[row], sxw[col], syh[row]);
            const auto dst =
                SkRect::MakeXYWH(dx[col], dy[row], dxw[col], dyh[row]);
            const auto mode_x = col == 1 ? hmode : tile_mode_t::stretch;
            const auto mode_y = row == 1 ? vmode : tile_mode_t::stretch;
            draw_cell(*ctx.canvas, img, src, dst, mode_x, mode_y, sampling,
                      paint);
        }
    }
}

void border_image::load()
{
    impl_->cached_snapshot = nullptr;
    source_height.set(0.f);
    source_width.set(0.f);
    implicit_width = implicit_height = 0.f;

    if (source.get().empty())
    {
        impl_->needs_reload = false;
        return;
    }

    impl_->cached_snapshot = load_image(*source);
    if (!impl_->cached_snapshot)
    {
        impl_->needs_reload = false;
        report_diagnostic({diagnostic_category::resources,
                           "BorderImage: Cannot open: " + *source});
        return;
    }
    impl_->cached_source = source.get();
    source_width.set(impl_->cached_snapshot->width());
    source_height.set(impl_->cached_snapshot->height());
    implicit_width = source_width;
    implicit_height = source_height;

    impl_->needs_reload = false;
}

} // namespace circle
