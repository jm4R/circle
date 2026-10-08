#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <private/gfx.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkPaint.h>
#include <include/core/SkRefCnt.h>

#include <cmath>
#include <cstring>

namespace circle {

namespace {

runtime* owner_runtime(text& value)
{
    if (auto* owner = value.scene())
        return &owner->runtime_service();
    return runtime::current();
}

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
    auto* runtime = ctx.runtime_service ? ctx.runtime_service
                                        : owner_runtime(*this);
    if (!runtime || !ctx.canvas || text_width_ == 0 || text_height_ == 0)
        return;

    gfx::font_context f = runtime->fonts().get(font);
    if (!f.typeface)
        return;

    const circle::color c = color;
    SkFont skFont(sk_ref_sp(f.typeface), f.size);
    SkFontMetrics metrics{};
    skFont.getMetrics(&metrics);
    const float line_height =
        metrics.fDescent - metrics.fAscent + metrics.fLeading;
    const float baseline = -metrics.fAscent;

    SkPaint paint;
    paint.setColor(SkColorSetARGB(gfx::apply_opacity(c.a, ctx.opacity),
                                  c.r, c.g, c.b));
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
                draw_decoration(y + metrics.fUnderlinePosition,
                                metrics.fUnderlineThickness);
            if (font.strikeout)
                draw_decoration(y + metrics.fStrikeoutPosition,
                                metrics.fStrikeoutThickness);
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

    const auto& str = *value;
    const bool wrapping = wrap_mode != no_wrap;
    const float wrap_width = static_cast<float>(*width);

    lines_.clear();
    unit natural_w{};

    for_each_line(str, [&](const char* l, std::size_t len) {
        const auto line_start = static_cast<std::size_t>(l - str.c_str());
        const float full_w = skFont.measureText(l, len, SkTextEncoding::kUTF8);
        if (static_cast<unit>(full_w) > natural_w)
        {
            natural_w = static_cast<unit>(full_w);
        }

        if (!wrapping || full_w <= wrap_width)
        {
            lines_.push_back({line_start, len});
            return;
        }

        // Greedy word-wrap: pack whole words onto a line, breaking only at
        // spaces. A single word wider than wrap_width is not split further
        // and is left to overflow, matching Qt Quick's WordWrap.
        struct word_span
        {
            std::size_t start;
            std::size_t length;
        };
        std::vector<word_span> words;
        std::size_t i = 0;
        while (i < len)
        {
            while (i < len && l[i] == ' ')
            {
                ++i;
            }
            const std::size_t start = i;
            while (i < len && l[i] != ' ')
            {
                ++i;
            }
            if (i > start)
            {
                words.push_back({start, i - start});
            }
        }
        if (words.empty())
        {
            lines_.push_back({line_start, len});
            return;
        }

        std::size_t cur_start = words.front().start;
        std::size_t cur_end = cur_start + words.front().length;
        for (std::size_t w = 1; w < words.size(); ++w)
        {
            const std::size_t candidate_end = words[w].start + words[w].length;
            const float candidate_w =
                skFont.measureText(l + cur_start, candidate_end - cur_start,
                                   SkTextEncoding::kUTF8);
            if (candidate_w > wrap_width)
            {
                lines_.push_back({line_start + cur_start, cur_end - cur_start});
                cur_start = words[w].start;
            }
            cur_end = candidate_end;
        }
        lines_.push_back({line_start + cur_start, cur_end - cur_start});
    });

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