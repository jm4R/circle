#include "private/text_layout.hpp"

#include <circle/runtime.hpp>
#include <circle/utils/utf8.hpp>

#include <private/gfx.hpp>
#include <private/text_shaping.hpp>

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

SkFont make_sk_font(const gfx::font_context& context)
{
    SkFont result(sk_ref_sp(context.typeface), context.size);
    if (context.oblique)
    {
        constexpr float slope = -0.2f;
        result.setSkewX(slope);
    }
#if defined(__APPLE__) || defined(_WIN32)
    // Core Text and DirectWrite report fractional advances; without this,
    // SkShaper rounds every advance to whole pixels.
    result.setSubpixel(true);
#endif
    return result;
}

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
    return make_sk_font(context);
}

float line_height_of(const SkFontMetrics& metrics)
{
    return std::ceil(metrics.fDescent - metrics.fAscent - 0.001f);
}

SkColor sk_color(color value, float opacity)
{
    return SkColorSetARGB(gfx::apply_opacity(value.a, opacity), value.r,
                          value.g, value.b);
}

void text_layout::layout(std::string text, const SkFont& font, text_wrap wrap,
                         float wrap_width, float tab_stop_distance)
{
    text_ = std::move(text);
    font_ = font;
    wrap_ = wrap;
    wrap_width_ = wrap_width;
    tab_stop_distance_ = tab_stop_distance;
    valid_ = true;

    paragraphs_.clear();
    std::size_t start = 0;
    while (true)
    {
        const auto line_break = text_.find('\n', start);
        if (line_break == std::string::npos)
        {
            paragraphs_.push_back(layout_paragraph(start, text_.size()));
            break;
        }
        paragraphs_.push_back(layout_paragraph(start, line_break));
        start = line_break + 1;
    }
    update_totals();
}

void text_layout::update(std::string text, const SkFont& font, text_wrap wrap,
                         float wrap_width, float tab_stop_distance)
{
    if (!valid_ || font != font_ || wrap != wrap_ ||
        wrap_width != wrap_width_ || tab_stop_distance != tab_stop_distance_)
    {
        layout(std::move(text), font, wrap, wrap_width, tab_stop_distance);
        return;
    }
    if (text == text_)
    {
        return;
    }

    const auto shorter = std::min(text.size(), text_.size());
    const auto prefix = static_cast<std::size_t>(
        std::mismatch(text.begin(), text.begin() + shorter, text_.begin())
            .first -
        text.begin());
    const auto suffix = static_cast<std::size_t>(
        std::mismatch(text.rbegin(), text.rbegin() + (shorter - prefix),
                      text_.rbegin())
            .first -
        text.rbegin());
    const auto old_change_end = text_.size() - suffix;
    const auto delta = static_cast<std::ptrdiff_t>(text.size()) -
                       static_cast<std::ptrdiff_t>(text_.size());

    // The changed paragraphs run from the one holding the first changed byte
    // to the one holding the first unchanged byte after the change, which
    // also covers joining paragraphs by removing a line break.
    const auto first = paragraph_at(prefix);
    const auto last = paragraph_at(old_change_end);
    const bool reaches_end = last + 1 == paragraphs_.size();
    const auto region_start = paragraphs_[first].start;
    const auto region_end =
        reaches_end
            ? std::size_t{}
            : static_cast<std::size_t>(
                  static_cast<std::ptrdiff_t>(paragraphs_[last + 1].start) +
                  delta);
    text_ = std::move(text);

    std::vector<paragraph> changed;
    std::size_t start = region_start;
    while (true)
    {
        const auto line_break = text_.find('\n', start);
        if (line_break == std::string::npos)
        {
            changed.push_back(layout_paragraph(start, text_.size()));
            break;
        }
        changed.push_back(layout_paragraph(start, line_break));
        start = line_break + 1;
        if (!reaches_end && start == region_end)
        {
            break;
        }
    }

    for (auto index = last + 1; index < paragraphs_.size(); ++index)
    {
        paragraphs_[index].start = static_cast<std::size_t>(
            static_cast<std::ptrdiff_t>(paragraphs_[index].start) + delta);
    }
    const auto kept_after = paragraphs_.erase(paragraphs_.begin() + first,
                                              paragraphs_.begin() + last + 1);
    paragraphs_.insert(kept_after, std::make_move_iterator(changed.begin()),
                       std::make_move_iterator(changed.end()));
    update_totals();
}

text_line text_layout::line(std::size_t index) const
{
    const auto& owner = paragraphs_[paragraph_of_line(index)];
    auto value = owner.lines[index - owner.first_line];
    value.start += owner.start;
    value.end += owner.start;
    return value;
}

std::size_t text_layout::line_at(std::size_t byte) const
{
    const auto& owner = paragraphs_[paragraph_at(byte)];
    const auto offset = byte - owner.start;
    const auto found =
        std::upper_bound(owner.lines.begin(), owner.lines.end(), offset,
                         [](std::size_t value, const text_line& line) {
                             return value < line.start;
                         });
    return owner.first_line +
           static_cast<std::size_t>(found - owner.lines.begin()) - 1;
}

float text_layout::x_at(std::size_t byte) const
{
    const auto& owner = paragraphs_[paragraph_at(byte)];
    return owner.x[index_of(owner, byte - owner.start)];
}

std::size_t text_layout::byte_at(std::size_t line, float x) const
{
    line = std::min(line, line_count_ - 1);
    const auto& owner = paragraphs_[paragraph_of_line(line)];
    const auto& value = owner.lines[line - owner.first_line];
    const auto first = index_of(owner, value.start);
    auto last = index_of(owner, value.end);
    if (value.wrapped && last > first)
    {
        --last;
    }
    auto best = first;
    for (auto current = first + 1; current <= last; ++current)
    {
        if (owner.graphemes[current] &&
            std::abs(x - owner.x[current]) < std::abs(x - owner.x[best]))
        {
            best = current;
        }
    }
    return owner.start + owner.offsets[best];
}

std::size_t text_layout::index_of(const paragraph& owner, std::size_t offset)
{
    return static_cast<std::size_t>(
        std::lower_bound(owner.offsets.begin(), owner.offsets.end(), offset) -
        owner.offsets.begin());
}

std::size_t text_layout::paragraph_at(std::size_t byte) const
{
    const auto found =
        std::upper_bound(paragraphs_.begin(), paragraphs_.end(), byte,
                         [](std::size_t value, const paragraph& owner) {
                             return value < owner.start;
                         });
    return static_cast<std::size_t>(found - paragraphs_.begin()) - 1;
}

std::size_t text_layout::paragraph_of_line(std::size_t line) const
{
    const auto found =
        std::upper_bound(paragraphs_.begin(), paragraphs_.end(), line,
                         [](std::size_t value, const paragraph& owner) {
                             return value < owner.first_line;
                         });
    return static_cast<std::size_t>(found - paragraphs_.begin()) - 1;
}

text_layout::paragraph text_layout::layout_paragraph(std::size_t start,
                                                     std::size_t end) const
{
    paragraph result;
    result.start = start;
    const std::string_view source{text_.data() + start, end - start};
    std::vector<std::int32_t> codepoints;
    for (auto offset = start; offset < end;
         offset = utf8::next_codepoint(text_, offset))
    {
        result.offsets.push_back(static_cast<std::uint32_t>(offset - start));
        codepoints.push_back(
            static_cast<std::int32_t>(utf8::decode_codepoint(text_, offset)));
    }
    const auto count = codepoints.size();
    result.offsets.push_back(static_cast<std::uint32_t>(end - start));
    result.right_to_left = is_right_to_left(source);

    // Left-to-right paragraphs are shaped once and their lines cut from the
    // result; bidirectional ones reshape (and reorder) every line.
    const bool cut_lines =
        text_shaping_available() && !contains_right_to_left(source);
    const auto shaped = cut_lines ? shape_paragraph(source, font_) : nullptr;
    const auto advances = cut_lines ? code_point_advances(*shaped, source)
                                    : code_point_advances(source, font_);
    const auto segments = segment_text(source);
    result.x.assign(count + 1, 0.0f);
    result.graphemes.resize(count + 1);
    for (std::size_t index = 0; index <= count; ++index)
    {
        result.graphemes[index] =
            (segments[result.offsets[index]] & grapheme_start) != 0;
    }

    const auto advance_at = [&](std::size_t index, float x) {
        if (codepoints[index] == '\t' && tab_stop_distance_ > 0)
        {
            return (std::floor(x / tab_stop_distance_) + 1) *
                       tab_stop_distance_ -
                   x;
        }
        return advances[index];
    };
    const auto is_tab = [&](std::size_t index) {
        return codepoints[index] == '\t' && tab_stop_distance_ > 0;
    };

    // Shapes [first, visible_end) of a line in tab-free pieces and assigns the
    // caret of every code point from first to last; a final line also gets
    // the caret after its last code point.
    const auto add_line = [&](std::size_t first, std::size_t last,
                              bool wrapped) {
        auto visible_end = last;
        if (wrapped)
        {
            while (visible_end > first && is_space(codepoints[visible_end - 1]))
            {
                --visible_end;
            }
        }
        std::vector<shaped_run> runs;
        float x = 0;
        float end_caret = 0;
        auto piece = first;
        while (piece < visible_end)
        {
            if (is_tab(piece))
            {
                result.x[piece] = x;
                x += advance_at(piece, x);
                end_caret = x;
                ++piece;
                continue;
            }
            auto piece_end = piece;
            while (piece_end < visible_end && !is_tab(piece_end))
            {
                ++piece_end;
            }
            const auto begin_byte = result.offsets[piece];
            const auto end_byte = result.offsets[piece_end];
            auto line = cut_lines
                            ? cut_line(*shaped, source, begin_byte, end_byte)
                            : shape_line(source.substr(begin_byte,
                                                       end_byte - begin_byte),
                                         font_, result.right_to_left);
            for (auto index = piece; index < piece_end; ++index)
            {
                result.x[index] = x + line.carets[index - piece];
            }
            end_caret = x + line.carets.back();
            runs.push_back({std::move(line.blob), x});
            x += line.width;
            piece = piece_end;
        }
        float width = x;
        for (auto index = visible_end; index < last; ++index)
        {
            result.x[index] = x;
            x += advance_at(index, x);
        }
        if (!wrapped)
        {
            result.x[last] = end_caret;
        }
        // Spaces may hang past the wrap width. They are not content then, and
        // their carets stay at the edge. In right-to-left text they are at the
        // left edge, where the line starts.
        if (wrap_ != text_wrap::none && !result.right_to_left)
        {
            auto words_end = last;
            while (words_end > first && is_space(codepoints[words_end - 1]))
            {
                --words_end;
            }
            if (words_end > first && words_end < last)
            {
                const float words_width =
                    words_end == visible_end ? width : result.x[words_end];
                if (width > wrap_width_)
                {
                    width = words_width;
                }
                const float edge = std::max(words_width, wrap_width_);
                const auto carets_end = wrapped ? last : last + 1;
                for (auto index = words_end; index < carets_end; ++index)
                {
                    result.x[index] = std::min(result.x[index], edge);
                }
            }
        }
        result.lines.push_back(
            {result.offsets[first], result.offsets[last], width, wrapped});
        result.runs.push_back(std::move(runs));
        result.content_width = std::max(result.content_width, width);
    };

    float x = 0;
    for (std::size_t current = 0; current < count; ++current)
    {
        x += advance_at(current, x);
    }
    result.natural_width = x;

    const bool at_words =
        wrap_ == text_wrap::word || wrap_ == text_wrap::word_or_anywhere;
    const bool anywhere =
        wrap_ == text_wrap::anywhere || wrap_ == text_wrap::word_or_anywhere;
    const auto grapheme_at = [&](std::size_t index) {
        return (segments[result.offsets[index]] & grapheme_start) != 0;
    };
    std::size_t line_start = 0;
    std::optional<std::size_t> word_break;
    x = 0;
    for (std::size_t current = 0; current < count; ++current)
    {
        if (current > line_start &&
            (segments[result.offsets[current]] & break_opportunity))
        {
            word_break = current;
        }
        float advance{};
        while (true)
        {
            advance = advance_at(current, x);
            if (wrap_ == text_wrap::none || is_space(codepoints[current]) ||
                current == line_start || x + advance <= wrap_width_)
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
                // Never split inside a grapheme cluster.
                auto candidate = current;
                while (candidate > line_start && !grapheme_at(candidate))
                {
                    --candidate;
                }
                if (candidate > line_start)
                {
                    split = candidate;
                }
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
                x += advance_at(moved, x);
            }
        }
        x += advance;
    }
    add_line(line_start, count, false);
    return result;
}

float text_layout::natural_width_of_paragraphs(std::size_t count) const
{
    float result = 0;
    for (std::size_t index = 0; index < std::min(count, paragraphs_.size());
         ++index)
    {
        result = std::max(result, paragraphs_[index].natural_width);
    }
    return result;
}

void text_layout::update_totals()
{
    line_count_ = 0;
    natural_width_ = 0;
    content_width_ = 0;
    for (auto& owner : paragraphs_)
    {
        owner.first_line = line_count_;
        line_count_ += owner.lines.size();
        natural_width_ = std::max(natural_width_, owner.natural_width);
        content_width_ = std::max(content_width_, owner.content_width);
    }
}

} // namespace circle::detail
