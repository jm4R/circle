#include "control_paint.hpp"
#include "text_shaping.hpp"

#include <circle/runtime.hpp>
#include <circle/font.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>
#include <include/core/SkRefCnt.h>

#include <algorithm>
#include <cmath>

namespace circle::detail {

vertical_text_layout center_text_vertically(float ascent, float descent,
                                             float y, float height)
{
    const float line_height = descent - ascent;
    const float top = y + (height - line_height) * 0.5f;
    return {top, top - ascent, line_height};
}

namespace {

SkColor sk_color(color c, float opacity)
{
    return SkColorSetARGB(gfx::apply_opacity(c.a, opacity), c.r, c.g, c.b);
}

std::size_t code_points_before(const std::string& value, std::size_t offset)
{
    return static_cast<std::size_t>(
        std::count_if(value.begin(), value.begin() + offset, [](char unit) {
            return (static_cast<unsigned char>(unit) & 0xc0) != 0x80;
        }));
}

// Control labels are shaped like Text, so fallback fonts and bidirectional
// runs render instead of missing-glyph boxes.
shaped_line shape_label(const std::string& value, const SkFont& font)
{
    return shape_line(value, font, is_right_to_left(value));
}

void draw_text(gfx::context ctx, const std::string& value, color ink,
               int pixel_size, float x, float y, float width, float height,
               float alignment, text_underline underline)
{
    if (!ctx.canvas || !ctx.runtime_service || value.empty())
        return;

    circle::font descriptor;
    descriptor.pixel_size = pixel_size;
    auto font_context = ctx.runtime_service->fonts().get(descriptor);
    if (!font_context.typeface)
        return;

    SkFont font(sk_ref_sp(font_context.typeface), font_context.size);
    SkFontMetrics metrics{};
    font.getMetrics(&metrics);
    const auto shaped = shape_label(value, font);
    const float left = x + (width - shaped.width) * alignment;
    const auto layout = center_text_vertically(
        metrics.fAscent, metrics.fDescent, y, height);

    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(sk_color(ink, ctx.opacity));
    if (shaped.blob)
    {
        ctx.canvas->drawTextBlob(shaped.blob, left, layout.baseline, paint);
    }
    if (underline.start < underline.end && underline.end <= value.size() &&
        !shaped.carets.empty())
    {
        const auto last = shaped.carets.size() - 1;
        const float start_caret = shaped.carets[std::min(
            last, code_points_before(value, underline.start))];
        const float end_caret = shaped.carets[std::min(
            last, code_points_before(value, underline.end))];
        SkScalar thickness = 0;
        SkScalar position = 0;
        if (!metrics.hasUnderlineThickness(&thickness) || thickness <= 0)
        {
            thickness = std::max(1.0f, font.getSize() / 14.0f);
        }
        if (!metrics.hasUnderlinePosition(&position))
        {
            position = metrics.fDescent * 0.4f;
        }
        const float top = layout.baseline + position;
        ctx.canvas->drawRect(
            SkRect::MakeXYWH(left + std::min(start_caret, end_caret), top,
                             std::abs(end_caret - start_caret), thickness),
            paint);
    }
}

} // namespace

void fill_rounded_rect(gfx::context ctx, float x, float y, float width,
                       float height, float radius, color fill)
{
    if (!ctx.canvas || width <= 0 || height <= 0)
        return;
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(sk_color(fill, ctx.opacity));
    SkRRect rr;
    rr.setRectXY(SkRect::MakeXYWH(x, y, width, height), radius, radius);
    ctx.canvas->drawRRect(rr, paint);
}

void stroke_rounded_rect(gfx::context ctx, float x, float y, float width,
                         float height, float radius, float stroke_width,
                         color stroke)
{
    if (!ctx.canvas || width <= 0 || height <= 0 || stroke_width <= 0)
        return;
    const float inset = stroke_width * 0.5f;
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(stroke_width);
    paint.setColor(sk_color(stroke, ctx.opacity));
    SkRRect rr;
    rr.setRectXY(SkRect::MakeLTRB(x + inset, y + inset,
                                  x + width - inset, y + height - inset),
                 std::max(0.0f, radius - inset),
                 std::max(0.0f, radius - inset));
    ctx.canvas->drawRRect(rr, paint);
}

void draw_centered_text(gfx::context ctx, const std::string& text, color ink,
                        int pixel_size, float x, float y, float width,
                        float height, text_underline underline)
{
    draw_text(ctx, text, ink, pixel_size, x, y, width, height, 0.5f, underline);
}

void draw_left_text(gfx::context ctx, const std::string& text, color ink,
                    int pixel_size, float x, float y, float height,
                    text_underline underline)
{
    draw_text(ctx, text, ink, pixel_size, x, y, 0, height, 0.0f, underline);
}

void draw_right_text(gfx::context ctx, const std::string& text, color ink,
                     int pixel_size, float right, float y, float height)
{
    draw_text(ctx, text, ink, pixel_size, right, y, 0, height, 1.0f, {});
}

unit measure_text_width(const std::string& text, int pixel_size)
{
    // The same font draw_text() paints with, so implicit sizes fit the text.
    if (auto* services = runtime::current())
    {
        circle::font descriptor;
        descriptor.pixel_size = pixel_size;
        auto font_context = services->fonts().get(descriptor);
        if (font_context.typeface)
        {
            SkFont font(sk_ref_sp(font_context.typeface), font_context.size);
            return shape_label(text, font).width;
        }
    }
    return static_cast<unit>(text.size()) * static_cast<unit>(pixel_size) *
           0.58f;
}

} // namespace circle::detail
