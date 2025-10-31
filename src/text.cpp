#include <circle/text.hpp>
#include <circle/application.hpp>
#include <include/core/SkSurface.h>
#include <private/circle_sdl.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>

#include <cstring>

namespace circle {

namespace {
template <typename F>
void for_each_line(const std::string& str, F&& f)
{
    auto b = str.begin();
    while (b != str.end())
    {
        auto e = std::find(b, str.end(), '\0');
        f(&*b);
        if (e == str.end())
            return;
        b = ++e;
    }
}
} // namespace

text::text()
{
    font.value_changed.connect([this] { recalculate_size(); });
    value.value_changed().connect([this] { recalculate_size(); });
    color.value_changed().connect([this] { dirty_ = true; });
    width = BIND_EQ(text_width_);
    height = BIND_EQ(text_height_);

    redraw_on(color, value);
    font.value_changed += [this] { redraw(); };
}

void text::draw(sdl::context ctx)
{
    render_text(ctx);

    if (ctx_.surface)
    {
        sk_sp<SkImage> image = ctx_.surface->makeImageSnapshot();
        if (image && ctx.canvas)
        {
            SkRect srcRect = SkRect::MakeWH(image->width(), image->height());
            SkRect dstRect = SkRect::MakeXYWH(render_x(), render_y(), width, height);
            
            SkPaint paint;
            paint.setAntiAlias(true);
            
            ctx.canvas->drawImageRect(image.get(), srcRect, dstRect, SkSamplingOptions(), &paint,
                                      SkCanvas::kStrict_SrcRectConstraint);
        }
    }
}

void text::recalculate_size()
{
    sdl::font_context f = app->fonts().get(font);

    unit w{};
    int lines{};
    for_each_line(value, [&](const char* l) {
        const unit cw = sdl::font_get_text_width(f, l);
        w = w > cw ? w : cw;
        ++lines;
    });
    text_width_ = w;
    text_height_ = lines ? (lines - 1) * sdl::font_get_line_skip(f) +
                               lines * sdl::font_get_line_height(f)
                         : 0;
    dirty_ = true;
}

void text::render_text(sdl::context ctx)
{
    if (!dirty_)
        return;

    sdl::texture_destroy(ctx_);
    
    if (text_width_ == 0 || text_height_ == 0)
    {
        dirty_ = false;
        return;
    }
    
    sdl::texture_init(ctx_, ctx, text_width_, text_height_);
    
    if (!ctx_.canvas)
    {
        dirty_ = false;
        return;
    }

    ctx_.canvas->clear(SK_ColorTRANSPARENT);
    
    sdl::font_context f = app->fonts().get(font);
    if (!f.typeface)
    {
        dirty_ = false;
        return;
    }
    
    circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    
    SkPaint paint;
    paint.setColor(SkColorSetARGB(c.a, c.r, c.g, c.b));
    paint.setAntiAlias(true);
    
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    float lineHeight = metrics.fDescent - metrics.fAscent + metrics.fLeading;
    float baseline = -metrics.fAscent;
    
    float y = baseline;
    for_each_line(value, [&](const char* l) {
        ctx_.canvas->drawSimpleText(l, strlen(l), SkTextEncoding::kUTF8,
                                    0, y, skFont, paint);
        y += lineHeight;
    });

    dirty_ = false;
}

} // namespace circle