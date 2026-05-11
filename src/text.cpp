#include <circle/application.hpp>
#include <circle/text.hpp>
#include <private/circle_sdl.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRefCnt.h>

#include <cmath>
#include <cstring>

namespace circle {

namespace {

template <typename F>
void for_each_line(const std::string& str, F&& f)
{
    if (str.empty())
        return;
    std::size_t start = 0;
    while (start <= str.size())
    {
        const auto end = str.find('\n', start);
        const auto line_end = (end == std::string::npos) ? str.size() : end;
        f(str.c_str() + start, line_end - start);
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
}

} // namespace

text::text()
{
    auto on_text_change = [this] {
        size_dirty_ = true;
        redraw();
    };
    font.value_changed.connect(on_text_change);
    value.value_changed().connect(on_text_change);
    color.value_changed().connect([this] { redraw(); });
}

void text::draw(sdl::context ctx)
{
    if (size_dirty_)
        recalculate_size();

    if (!ctx.canvas || text_width_ == 0 || text_height_ == 0)
        return;

    sdl::font_context f = app->fonts().get(font);
    if (!f.typeface)
        return;

    const circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    const float line_height =
        metrics.fDescent - metrics.fAscent + metrics.fLeading;
    const float baseline = -metrics.fAscent;

    SkPaint paint;
    paint.setColor(SkColorSetARGB(c.a, c.r, c.g, c.b));
    paint.setAntiAlias(true);

    ctx.canvas->save();
    ctx.canvas->translate(render_x(), render_y());

    float y = baseline;
    for_each_line(value, [&](const char* l, std::size_t len) {
        ctx.canvas->drawSimpleText(l, len, SkTextEncoding::kUTF8, 0, y, skFont,
                                   paint);

        if (font.underline || font.strikeout)
        {
            const float lw = skFont.measureText(l, len, SkTextEncoding::kUTF8);
            auto draw_decoration = [&](float raw_pos, float raw_thickness) {
                const float thickness =
                    std::max(1.0f, std::round(raw_thickness));
                const float top = std::round(raw_pos - thickness * 0.5f);
                ctx.canvas->drawRect(
                    SkRect::MakeLTRB(0, top, lw, top + thickness), paint);
            };
            if (font.underline)
                draw_decoration(y + metrics.fUnderlinePosition,
                                metrics.fUnderlineThickness);
            if (font.strikeout)
                draw_decoration(y + metrics.fStrikeoutPosition,
                                metrics.fStrikeoutThickness);
        }

        y += line_height;
    });

    ctx.canvas->restore();
}

void text::recalculate_size()
{
    sdl::font_context f = app->fonts().get(font);
    if (!f.typeface)
    {
        text_width_ = text_height_ = {};
        width = height = {};
        size_dirty_ = false;
        return;
    }

    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    const float line_height =
        metrics.fDescent - metrics.fAscent + metrics.fLeading;
    const float cap_height = metrics.fDescent - metrics.fAscent;

    unit w{};
    int lines{};
    for_each_line(value, [&](const char* l, std::size_t len) {
        const float cw = skFont.measureText(l, len, SkTextEncoding::kUTF8);
        if (static_cast<unit>(cw) > w)
            w = static_cast<unit>(cw);
        ++lines;
    });

    text_width_ = w;
    text_height_ =
        lines > 0 ? static_cast<unit>((lines - 1) * line_height + cap_height)
                  : unit{};
    width = text_width_;
    height = text_height_;

    size_dirty_ = false;
}

} // namespace circle