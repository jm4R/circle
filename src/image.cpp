#include <circle/image.hpp>
#include <private/circle_sdl.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkImage.h>
#include <include/core/SkPaint.h>
#include <include/core/SkSurface.h>

#include <algorithm>

namespace circle {

image::image()
{
    source_width = BIND_EQ(loaded_width_);
    source_height = BIND_EQ(loaded_height_);
    width = BIND(source_width, loaded_width_,
                 std::min(source_width, loaded_width_));
    height = BIND(source_height, loaded_height_,
                  std::min(source_height, loaded_height_));

    source.value_changed().connect([this] { dirty_ = true; });
    redraw_on(source);
}

void image::draw(sdl::context ctx)
{
    load(ctx);

    if (!ctx.canvas || !ctx_.surface)
        return;
    
    sk_sp<SkImage> image = ctx_.surface->makeImageSnapshot();
    if (!image)
        return;
    
    SkRect srcRect = SkRect::MakeWH(image->width(), image->height());
    SkRect dstRect = SkRect::MakeXYWH(render_x(), render_y(), width, height);
    
    SkPaint paint;
    paint.setAntiAlias(true);
    
    ctx.canvas->drawImageRect(image.get(), srcRect, dstRect, SkSamplingOptions(), &paint,
                              SkCanvas::kStrict_SrcRectConstraint);
}

void image::load(sdl::context ctx)
{
    if (!dirty_)
        return;

    sdl::texture_destroy(ctx_);

    if (source.get().empty())
        return;

    sdl::image_init(ctx_, ctx, source.get().c_str());
    if (!ctx_.texture)
        return;

    const sdl::size size = sdl::texture_size(ctx_);
    loaded_width_ = size.w;
    loaded_height_ = size.h;

    if (loaded_width_ > source_width || loaded_height_ > source_height)
    {
        // TODO: resize
    }

    dirty_ = false;
}

} // namespace circle