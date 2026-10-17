#include <circle/accessibility.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <private/gfx.hpp>

#include "private/text_capitalization.hpp"
#include "private/text_layout.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRefCnt.h>

#include <cmath>
#include <limits>

namespace circle {

namespace {

runtime* owner_runtime(text& value)
{
    if (auto* owner = value.scene())
    {
        return &owner->runtime_service();
    }
    return runtime::current();
}

detail::text_wrap to_text_wrap(text::wrap_mode_t mode)
{
    switch (mode)
    {
    case text::word_wrap:
        return detail::text_wrap::word;
    case text::wrap_anywhere:
        return detail::text_wrap::anywhere;
    case text::wrap:
        return detail::text_wrap::word_or_anywhere;
    case text::no_wrap:
        break;
    }
    return detail::text_wrap::none;
}

} // namespace

text_item::text_item()
{
    auto on_text_change = [this] { recalculate_size(); };
    font.value_changed.connect(on_text_change);
    value.value_changed().connect(on_text_change);
    wrap_mode.value_changed().connect(on_text_change);
    font_size_mode.value_changed().connect(on_text_change);
    minimum_pixel_size.value_changed().connect(on_text_change);
    minimum_point_size.value_changed().connect(on_text_change);
    width.value_changed().connect([this] {
        if (wrap_mode != no_wrap || font_size_mode != fixed_size)
        {
            recalculate_size();
        }
    });
    height.value_changed().connect([this] {
        if (font_size_mode == vertical_fit || font_size_mode == fit)
        {
            recalculate_size();
        }
    });
    redraw_on(horizontal_alignment, vertical_alignment, style, style_color);
    color.value_changed().connect([this] { redraw(); });
    recalculate_size();
}

void text_item::draw(gfx::context ctx)
{
    auto* runtime =
        ctx.runtime_service ? ctx.runtime_service : owner_runtime(*this);
    if (!runtime || !ctx.canvas || text_width_ == 0 || text_height_ == 0)
    {
        return;
    }

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        return;
    }

    const circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), render_font_size_);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);
    const float line_height =
        metrics.fDescent - metrics.fAscent + metrics.fLeading;
    const float baseline = -metrics.fAscent;

    SkPaint paint;
    paint.setColor(
        SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity), c.r, c.g, c.b));
    paint.setAntiAlias(true);

    const auto& str = display_text_;
    const float vertical_offset =
        vertical_alignment == align_bottom    ? *height - text_height_
        : vertical_alignment == align_vcenter ? (*height - text_height_) / 2
                                              : 0;
    float y = baseline + vertical_offset;
    for (const auto& ln : lines_)
    {
        const char* l = str.c_str() + ln.start;
        const float lw =
            skFont.measureText(l, ln.length, SkTextEncoding::kUTF8);
        const float x = horizontal_alignment == align_right ? *width - lw
                        : horizontal_alignment == align_hcenter
                            ? (*width - lw) / 2
                            : 0;
        if (style != normal)
        {
            SkPaint decoration = paint;
            const circle::color shade = *style_color;
            decoration.setColor(
                SkColorSetARGB(gfx::apply_opacity(shade.a, ctx.opacity),
                               shade.r, shade.g, shade.b));
            if (style == outline)
            {
                decoration.setStyle(SkPaint::kStroke_Style);
                decoration.setStrokeWidth(2);
            }
            const float offset = style == raised ? 1 : style == sunken ? -1 : 0;
            ctx.canvas->drawSimpleText(l, ln.length, SkTextEncoding::kUTF8, x,
                                       y + offset, skFont, decoration);
        }
        ctx.canvas->drawSimpleText(l, ln.length, SkTextEncoding::kUTF8, x, y,
                                   skFont, paint);

        if (font.underline || font.strikeout)
        {
            auto draw_decoration = [&](float raw_pos, float raw_thickness) {
                const float thickness =
                    std::max(1.0f, std::round(raw_thickness));
                const float top = std::round(raw_pos - thickness * 0.5f);
                ctx.canvas->drawRect(
                    SkRect::MakeLTRB(x, top, x + lw, top + thickness), paint);
            };
            if (font.underline)
            {
                draw_decoration(y + metrics.fUnderlinePosition,
                                metrics.fUnderlineThickness);
            }
            if (font.strikeout)
            {
                draw_decoration(y + metrics.fStrikeoutPosition,
                                metrics.fStrikeoutThickness);
            }
        }

        y += line_height;
    }
}

void text_item::recalculate_size()
{
    auto* runtime = owner_runtime(*this);
    if (!runtime)
    {
        text_width_ = text_height_ = {};
        implicit_width = implicit_height = {};
        lines_.clear();
        return;
    }
    // implicit_width, assigned below, feeds back into width via BIND_EQ when
    // width isn't explicitly set. Without this guard that would re-enter
    // here synchronously (mirrors QQuickTextPrivate::updateSizeRecursionGuard).
    if (recalculating_)
    {
        return;
    }
    recalculating_ = true;
    display_text_ = detail::capitalize_text(*text, *font.capitalization);

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        text_width_ = text_height_ = {};
        implicit_width = implicit_height = {};
        lines_.clear();
        recalculating_ = false;
        return;
    }

    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    render_font_size_ = f.size;
    if (font_size_mode != fixed_size && !value->empty())
    {
        const float minimum = std::min(
            f.size, std::max(1.f, *font.pixel_size > 0
                                      ? static_cast<float>(*minimum_pixel_size)
                                      : *minimum_point_size * (96.f / 72.f)));
        const auto fits = [&](float size) {
            skFont.setSize(size);
            detail::text_layout layout;
            layout.layout(
                display_text_, skFont,
                font_size_mode == horizontal_fit ? detail::text_wrap::none
                                                 : to_text_wrap(*wrap_mode),
                wrap_mode != no_wrap ? *width
                                     : std::numeric_limits<float>::infinity(),
                0);
            SkFontMetrics metrics;
            skFont.getMetrics(&metrics);
            const float h =
                layout.line_count() * (metrics.fDescent - metrics.fAscent) +
                (layout.line_count() - 1) * metrics.fLeading;
            return (font_size_mode == vertical_fit ||
                    layout.content_width() <= *width) &&
                   (font_size_mode == horizontal_fit || h <= *height);
        };
        float lower = f.size;
        if (!fits(f.size))
        {
            lower = minimum;
            float upper = f.size;
            for (int iteration = 0; iteration < 16; ++iteration)
            {
                const float candidate = (lower + upper) / 2;
                if (fits(candidate))
                {
                    lower = candidate;
                }
                else
                {
                    upper = candidate;
                }
            }
        }
        render_font_size_ = lower;
        skFont.setSize(render_font_size_);
    }
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    const float line_height =
        metrics.fDescent - metrics.fAscent + metrics.fLeading;
    const float cap_height = metrics.fDescent - metrics.fAscent;

    lines_.clear();
    unit natural_w{};
    if (!value->empty())
    {
        detail::text_layout layout;
        const bool wrapping = wrap_mode != no_wrap;
        layout.layout(display_text_, skFont, to_text_wrap(*wrap_mode),
                      wrapping ? static_cast<float>(*width)
                               : std::numeric_limits<float>::infinity(),
                      0);
        for (std::size_t index = 0; index < layout.line_count(); ++index)
        {
            const auto line = layout.line(index);
            lines_.push_back({line.start, line.end - line.start});
        }
        natural_w = static_cast<unit>(layout.natural_width());
    }

    text_width_ = natural_w;
    text_height_ =
        lines_.empty()
            ? unit{}
            : static_cast<unit>((lines_.size() - 1) * line_height + cap_height);

    implicit_width = natural_w;
    implicit_height = text_height_;

    recalculating_ = false;
    redraw();
}

void text_item::describe_accessibility(
    accessible_description& description) const
{
    item::describe_accessibility(description);
    description.role = accessible_role::static_text;
    description.name = *text;
}

} // namespace circle
