#include "private/text_layout.hpp"

#include <circle/runtime.hpp>
#include <circle/utils/utf8.hpp>

#include <private/gfx.hpp>

#include <include/core/SkRefCnt.h>

#include <algorithm>
#include <cmath>

namespace circle::detail {
namespace {

bool is_space(std::int32_t codepoint)
{
    return codepoint == ' ' || codepoint == '\t';
}

} // namespace

std::optional<SkFont> make_sk_font(const circle::font& font)
{
    auto* services = runtime::current();
    if (!services)
    {
        return {};
    }
    const auto context = services->fonts().get(font);
    if (!context.typeface)
    {
        return {};
    }
    return SkFont(sk_ref_sp(context.typeface), context.size);
}

SkColor sk_color(color value, float opacity)
{
    return SkColorSetARGB(gfx::apply_opacity(value.a, opacity), value.r,
                          value.g, value.b);
}

void text_layout::layout(const std::string& text, const SkFont& font,
                         text_wrap wrap, float wrap_width,
                         float tab_stop_distance)
{
    offsets_.clear();
    codepoints_.clear();
    lines_.clear();
    natural_width_ = 0;
    tab_stop_distance_ = tab_stop_distance;

    for (std::size_t offset = 0; offset < text.size();
         offset = utf8::next_codepoint(text, offset))
    {
        offsets_.push_back(offset);
        codepoints_.push_back(
            static_cast<std::int32_t>(utf8::decode_codepoint(text, offset)));
    }
    const auto count = codepoints_.size();
    offsets_.push_back(text.size());

    std::vector<SkGlyphID> glyphs(count);
    font.unicharsToGlyphs(codepoints_, glyphs);
    advances_.assign(count, 0.0f);
    font.getWidths(glyphs, advances_);
    x_.assign(count + 1, 0.0f);

    std::size_t first = 0;
    while (true)
    {
        auto last = first;
        while (last < count && codepoints_[last] != '\n')
        {
            ++last;
        }
        layout_paragraph(first, last, wrap, wrap_width);
        if (last == count)
        {
            break;
        }
        first = last + 1;
    }
}

float text_layout::content_width() const
{
    float widest = 0;
    for (const auto& line : lines_)
    {
        widest = std::max(widest, line.width);
    }
    return widest;
}

std::size_t text_layout::line_at(std::size_t byte) const
{
    const auto found =
        std::upper_bound(lines_.begin(), lines_.end(), byte,
                         [](std::size_t value, const text_line& line) {
                             return value < line.start;
                         });
    return found == lines_.begin()
               ? 0
               : static_cast<std::size_t>(found - lines_.begin()) - 1;
}

float text_layout::x_at(std::size_t byte) const
{
    return x_[index_of(byte)];
}

std::size_t text_layout::byte_at(std::size_t line, float x) const
{
    const auto& value = lines_[std::min(line, lines_.size() - 1)];
    const auto first = index_of(value.start);
    auto last = index_of(value.end);
    if (value.wrapped && last > first)
    {
        --last;
    }
    auto best = first;
    for (auto current = first + 1; current <= last; ++current)
    {
        if (std::abs(x - x_[current]) < std::abs(x - x_[best]))
        {
            best = current;
        }
    }
    return offsets_[best];
}

std::size_t text_layout::index_of(std::size_t byte) const
{
    return static_cast<std::size_t>(
        std::lower_bound(offsets_.begin(), offsets_.end(), byte) -
        offsets_.begin());
}

float text_layout::advance_at(std::size_t index, float x) const
{
    if (codepoints_[index] == '\t' && tab_stop_distance_ > 0)
    {
        return (std::floor(x / tab_stop_distance_) + 1) * tab_stop_distance_ -
               x;
    }
    return advances_[index];
}

void text_layout::layout_paragraph(std::size_t first, std::size_t last,
                                   text_wrap wrap, float wrap_width)
{
    float x = 0;
    for (auto current = first; current < last; ++current)
    {
        x += advance_at(current, x);
    }
    natural_width_ = std::max(natural_width_, x);

    const bool at_words =
        wrap == text_wrap::word || wrap == text_wrap::word_or_anywhere;
    const bool anywhere =
        wrap == text_wrap::anywhere || wrap == text_wrap::word_or_anywhere;
    auto line_start = first;
    std::optional<std::size_t> word_break;
    x = 0;
    for (auto current = first; current < last; ++current)
    {
        float advance{};
        while (true)
        {
            x_[current] = x;
            advance = advance_at(current, x);
            if (wrap == text_wrap::none || is_space(codepoints_[current]) ||
                current == line_start || x + advance <= wrap_width)
            {
                break;
            }
            std::optional<std::size_t> split;
            if (at_words && word_break && *word_break > line_start)
            {
                split = word_break;
            }
            else if (anywhere)
            {
                split = current;
            }
            if (!split)
            {
                break;
            }
            add_line(line_start, *split, true);
            line_start = *split;
            word_break.reset();
            x = 0;
            for (auto moved = *split; moved < current; ++moved)
            {
                x_[moved] = x;
                x += advance_at(moved, x);
            }
        }
        x += advance;
        if (is_space(codepoints_[current]))
        {
            word_break = current + 1;
        }
    }
    x_[last] = x;
    add_line(line_start, last, false);
}

void text_layout::add_line(std::size_t first, std::size_t last, bool wrapped)
{
    auto visible_end = last;
    if (wrapped)
    {
        while (visible_end > first && is_space(codepoints_[visible_end - 1]))
        {
            --visible_end;
        }
    }
    float width = 0;
    if (visible_end > first)
    {
        width = x_[visible_end - 1] +
                advance_at(visible_end - 1, x_[visible_end - 1]);
    }
    lines_.push_back({offsets_[first], offsets_[last], width, wrapped});
}

} // namespace circle::detail
