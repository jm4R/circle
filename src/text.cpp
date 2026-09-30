#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <private/gfx.hpp>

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

<<<<<<< HEAD
runtime* owner_runtime(text& value)
{
    if (auto* owner = value.scene())
        return &owner->runtime_service();
    return runtime::current();
}

template <typename F>
void for_each_line(const std::string& str, F&& f)
=======
detail::text_wrap to_text_wrap(text::wrap_mode_t mode)
>>>>>>> 85abb82 (Add multi-line text_edit sharing the editing model with text_input)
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

text::text()
{
    auto on_text_change = [this] { recalculate_size(); };
    font.value_changed.connect(on_text_change);
    value.value_changed().connect(on_text_change);
    wrap_mode.value_changed().connect(on_text_change);
    width.value_changed().connect([this] {
        if (wrap_mode != no_wrap)
        {
            recalculate_size();
        }
    });
    color.value_changed().connect([this] { redraw(); });
    recalculate_size();
}

void text::draw(gfx::context ctx)
{
<<<<<<< HEAD
    auto* runtime = ctx.runtime_service ? ctx.runtime_service
                                        : owner_runtime(*this);
    if (!runtime || !ctx.canvas || text_width_ == 0 || text_height_ == 0)
=======
    if (!runtime::current() || !ctx.canvas || text_width_ == 0 ||
        text_height_ == 0)
    {
>>>>>>> 85abb82 (Add multi-line text_edit sharing the editing model with text_input)
        return;
    }

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
    {
        return;
    }

    const circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);
    const float line_height =
        metrics.fDescent - metrics.fAscent + metrics.fLeading;
    const float baseline = -metrics.fAscent;

    SkPaint paint;
    paint.setColor(
        SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity), c.r, c.g, c.b));
    paint.setAntiAlias(true);

    const auto& str = *value;
    float y = baseline;
    for (const auto& ln : lines_)
    {
        const char* l = str.c_str() + ln.start;
        ctx.canvas->drawSimpleText(l, ln.length, SkTextEncoding::kUTF8, 0, y,
                                   skFont, paint);

        if (font.underline || font.strikeout)
        {
            const float lw =
                skFont.measureText(l, ln.length, SkTextEncoding::kUTF8);
            auto draw_decoration = [&](float raw_pos, float raw_thickness) {
                const float thickness =
                    std::max(1.0f, std::round(raw_thickness));
                const float top = std::round(raw_pos - thickness * 0.5f);
                ctx.canvas->drawRect(
                    SkRect::MakeLTRB(0, top, lw, top + thickness), paint);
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

void text::recalculate_size()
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
        layout.layout(*value, skFont, to_text_wrap(*wrap_mode),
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

} // namespace circle