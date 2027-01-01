#include "control_paint.hpp"
#include "text_layout.hpp"
#include "text_shaping.hpp"

#include <circle/font.hpp>
#include <circle/runtime.hpp>

#include <private/context_access.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRRect.h>
#include <include/core/SkRefCnt.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace circle::detail {

label_font::label_font(const theme& palette)
    : family{palette.control_font_family},
      pixel_size{palette.control_font_size},
      weight{palette.control_font_weight}
{
}

label_font::label_font(const font& source)
    : family{*source.family},
      pixel_size{*source.pixel_size},
      weight{*source.weight}
{
}

namespace {
gfx::font_context find_font(runtime& services, const label_font& source)
{
    font descriptor;
    descriptor.family = source.family;
    descriptor.pixel_size = source.pixel_size;
    descriptor.weight = source.weight;
    return services.fonts().get(descriptor);
}
} // namespace

vertical_text_layout center_text_vertically(float ascent, float descent,
                                            float y, float height)
{
    const float line_height = descent - ascent;
    const float top = y + (height - line_height) * 0.5f;
    return {top, top - ascent, line_height};
}

namespace {

std::size_t code_points_before(const std::string& value, std::size_t offset)
{
    return static_cast<std::size_t>(
        std::count_if(value.begin(), value.begin() + offset, [](char unit) {
            return (static_cast<unsigned char>(unit) & 0xc0) != 0x80;
        }));
}

// Lines of a label: like a Qt Quick Text in a control, "\n" breaks lines.
std::vector<std::pair<std::size_t, std::size_t>>
    label_lines(const std::string& value)
{
    std::vector<std::pair<std::size_t, std::size_t>> lines;
    std::size_t begin = 0;
    while (true)
    {
        const auto end = value.find('\n', begin);
        lines.emplace_back(begin,
                           end == std::string::npos ? value.size() : end);
        if (end == std::string::npos)
        {
            return lines;
        }
        begin = end + 1;
    }
}

void draw_text(gfx::context ctx, const std::string& value, color ink,
               const label_font& text_font, float x, float y, float width,
               float height, float alignment, text_underline underline,
               bool elide = false)
{
    if (!ctx.canvas || !gfx::runtime_of(ctx) || value.empty())
    {
        return;
    }

    auto font_context = find_font(*gfx::runtime_of(ctx), text_font);
    if (!font_context.typeface)
    {
        return;
    }

    auto font = make_sk_font(font_context);
    SkFontMetrics metrics{};
    font.getMetrics(&metrics);
    const auto lines = label_lines(value);
    const float line_height = line_height_of(metrics);
    const auto layout = center_text_vertically(
        metrics.fAscent,
        metrics.fAscent + line_height * static_cast<float>(lines.size()), y,
        height);

    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(sk_color(ink, ctx.opacity));
    for (std::size_t index = 0; index < lines.size(); ++index)
    {
        const auto [begin, end] = lines[index];
        std::string line = value.substr(begin, end - begin);
        auto label = shape_label(line, font);
        std::size_t kept = line.size();
        if (elide && lines.size() == 1 && exceeds_width(label->width, width))
        {
            auto elided = elide_text(line, font, width, text_elide::right);
            line = std::move(elided.text);
            kept = elided.prefix;
            label = shape_label(line, font);
        }
        const auto& shaped = *label;
        const float spare = width - shaped.width;
        const float left =
            x + (elide ? std::max(0.0f, spare) : spare) * alignment;
        const float baseline =
            layout.baseline + line_height * static_cast<float>(index);
        if (shaped.blob)
        {
            ctx.canvas->drawTextBlob(shaped.blob, left, baseline, paint);
        }
        if (underline.start < underline.end && underline.start >= begin &&
            underline.end <= begin + kept && !shaped.carets.empty())
        {
            const auto last = shaped.carets.size() - 1;
            const float start_caret = shaped.carets[std::min(
                last, code_points_before(line, underline.start - begin))];
            const float end_caret = shaped.carets[std::min(
                last, code_points_before(line, underline.end - begin))];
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
            ctx.canvas->drawRect(
                SkRect::MakeXYWH(left + std::min(start_caret, end_caret),
                                 baseline + position,
                                 std::abs(end_caret - start_caret), thickness),
                paint);
        }
    }
}

} // namespace

void fill_rounded_rect(gfx::context ctx, float x, float y, float width,
                       float height, float radius, color fill)
{
    if (!ctx.canvas || width <= 0 || height <= 0)
    {
        return;
    }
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
    {
        return;
    }
    const float inset = stroke_width * 0.5f;
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(stroke_width);
    paint.setColor(sk_color(stroke, ctx.opacity));
    SkRRect rr;
    rr.setRectXY(SkRect::MakeLTRB(x + inset, y + inset, x + width - inset,
                                  y + height - inset),
                 std::max(0.0f, radius - inset),
                 std::max(0.0f, radius - inset));
    ctx.canvas->drawRRect(rr, paint);
}

void draw_elided_text(gfx::context ctx, const std::string& text, color ink,
                      const label_font& text_font, float x, float y,
                      float width, float height, float alignment,
                      text_underline underline)
{
    draw_text(ctx, text, ink, text_font, x, y, width, height, alignment,
              underline, true);
}

void draw_centered_text(gfx::context ctx, const std::string& text, color ink,
                        const label_font& text_font, float x, float y,
                        float width, float height, text_underline underline)
{
    draw_elided_text(ctx, text, ink, text_font, x, y, width, height, 0.5f,
                     underline);
}

void draw_left_text(gfx::context ctx, const std::string& text, color ink,
                    const label_font& text_font, float x, float y, float height,
                    text_underline underline)
{
    draw_text(ctx, text, ink, text_font, x, y, 0, height, 0.0f, underline);
}

void draw_label_text(gfx::context ctx, const std::string& text, color ink,
                     const label_font& text_font, float x, float right, float y,
                     float height, text_underline underline)
{
    draw_elided_text(ctx, text, ink, text_font, x, y, right - x, height,
                     is_right_to_left(text) ? 1.0f : 0.0f, underline);
}

void draw_right_text(gfx::context ctx, const std::string& text, color ink,
                     const label_font& text_font, float right, float y,
                     float height)
{
    draw_text(ctx, text, ink, text_font, right, y, 0, height, 1.0f, {});
}

unit measure_text_width(const std::string& text, const label_font& text_font)
{
    // The same font draw_text() paints with, so implicit sizes fit the text.
    if (auto* services = runtime::current())
    {
        auto font_context = find_font(*services, text_font);
        if (font_context.typeface)
        {
            auto font = make_sk_font(font_context);
            unit widest{};
            for (const auto [begin, end] : label_lines(text))
            {
                widest = std::max(
                    widest,
                    unit{shape_label(text.substr(begin, end - begin), font)
                             ->width});
            }
            return widest;
        }
    }
    unit widest{};
    for (const auto [begin, end] : label_lines(text))
    {
        widest = std::max(widest, static_cast<unit>(end - begin));
    }
    return widest * static_cast<unit>(text_font.pixel_size) * 0.58f;
}

unit measure_text_height(const std::string& text, const label_font& text_font)
{
    const auto lines =
        static_cast<unit>(std::count(text.begin(), text.end(), '\n') + 1);
    if (auto* services = runtime::current())
    {
        auto font_context = find_font(*services, text_font);
        if (font_context.typeface)
        {
            auto font = make_sk_font(font_context);
            SkFontMetrics metrics{};
            font.getMetrics(&metrics);
            return lines * line_height_of(metrics);
        }
    }
    return lines * static_cast<unit>(text_font.pixel_size) * 1.2f;
}

unit centered_text_baseline(const std::string& text,
                            const label_font& text_font, unit y, unit height)
{
    unit ascent = static_cast<unit>(text_font.pixel_size) * 0.93f;
    if (auto* services = runtime::current())
    {
        const auto font_context = find_font(*services, text_font);
        if (font_context.typeface)
        {
            SkFontMetrics metrics{};
            make_sk_font(font_context).getMetrics(&metrics);
            ascent = -metrics.fAscent;
        }
    }
    return y + (height - measure_text_height(text, text_font)) / 2 + ascent;
}

unit extra_label_lines_height(const std::string& text,
                              const label_font& text_font)
{
    if (text.find('\n') == std::string::npos)
    {
        return 0;
    }
    return measure_text_height(text, text_font) -
           measure_text_height({}, text_font);
}

unit label_control_height(const std::string& text, const label_font& text_font,
                          unit minimum)
{
    return std::max(minimum + extra_label_lines_height(text, text_font),
                    measure_text_height(text, text_font));
}

} // namespace circle::detail
