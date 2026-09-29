#pragma once

#include <circle/color.hpp>
#include <circle/font.hpp>

#include <include/core/SkColor.h>
#include <include/core/SkFont.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace circle::detail {

std::optional<SkFont> make_sk_font(const circle::font& font);
SkColor sk_color(color value, float opacity);

enum class text_wrap
{
    none,
    word,
    anywhere,
    word_or_anywhere,
};

struct text_line
{
    // Byte range of the line's code points, excluding a terminating '\n'.
    std::size_t start{};
    std::size_t end{};
    // Advance up to the end of the line; trailing whitespace of a wrapped
    // line hangs past the wrap width and is not counted.
    float width{};
    // True when the line ends because of wrapping rather than '\n' or the
    // end of the text. Its end offset then belongs to the next line.
    bool wrapped{};
};

// Breaks UTF-8 text into lines and positions every code point using the
// font's glyph advances, the same metrics SkCanvas::drawSimpleText uses.
// There is always at least one line; empty paragraphs produce empty lines.
class text_layout
{
public:
    // A tab advances to the next multiple of tab_stop_distance; a
    // non-positive distance measures it like any other glyph.
    void layout(const std::string& text, const SkFont& font, text_wrap wrap,
                float wrap_width, float tab_stop_distance);

    const std::vector<text_line>& lines() const { return lines_; }
    float natural_width() const { return natural_width_; }
    float content_width() const;

    // Line holding the caret at a code point boundary. A wrap position
    // belongs to the line it starts.
    std::size_t line_at(std::size_t byte) const;
    // Horizontal caret position within its line.
    float x_at(std::size_t byte) const;
    // Nearest caret position of the line to x, measured within the line.
    std::size_t byte_at(std::size_t line, float x) const;

    // Calls f(start, end, x) for every tab-free run of a line.
    template <typename F>
    void for_each_run(std::size_t line, F&& f) const
    {
        const auto& value = lines_[line];
        auto first = index_of(value.start);
        const auto last = index_of(value.end);
        for (auto current = first; current <= last; ++current)
        {
            const bool at_tab = current < last &&
                                codepoints_[current] == '\t' &&
                                tab_stop_distance_ > 0;
            if (current == last || at_tab)
            {
                if (current > first)
                {
                    f(offsets_[first], offsets_[current], x_[first]);
                }
                first = current + 1;
            }
        }
    }

private:
    std::size_t index_of(std::size_t byte) const;
    void layout_paragraph(std::size_t first, std::size_t last, text_wrap wrap,
                          float wrap_width);
    float advance_at(std::size_t index, float x) const;
    void add_line(std::size_t first, std::size_t last, bool wrapped);

    std::vector<std::size_t> offsets_;
    std::vector<std::int32_t> codepoints_;
    std::vector<float> advances_;
    std::vector<float> x_;
    std::vector<text_line> lines_;
    float natural_width_{};
    float tab_stop_distance_{};
};

} // namespace circle::detail
