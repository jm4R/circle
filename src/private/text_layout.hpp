#pragma once

#include <circle/color.hpp>
#include <circle/font.hpp>
#include <circle/utils/gfx.hpp>

#include <include/core/SkColor.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkRefCnt.h>
#include <include/core/SkTextBlob.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace circle::detail {

SkFont make_sk_font(const gfx::font_context& context);
std::optional<SkFont> make_sk_font(const circle::font& font);
SkColor sk_color(color value, float opacity);

// Height of one text line: ascent plus descent rounded up to whole pixels,
// without leading (QTextLine::height() as stacked by QQuickText, TextEdit and
// TextInput).
float line_height_of(const SkFontMetrics& metrics);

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

// Breaks UTF-8 text into lines at Unicode line break opportunities and shapes
// every line (HarfBuzz, font fallback and bidi reordering where available).
// Each code point boundary gets the caret position of the shaped line, so
// drawing, carets and hit testing agree. There is always at least one line;
// empty paragraphs produce empty lines. The layout is kept per paragraph, so
// update() only lays out again the paragraphs an edit touched.
class text_layout
{
public:
    // A tab advances to the next multiple of tab_stop_distance; a
    // non-positive distance measures it like any other glyph.
    void layout(std::string text, const SkFont& font, text_wrap wrap,
                float wrap_width, float tab_stop_distance);
    // Like layout(), but when only the text changed it keeps the paragraphs
    // outside the changed byte range.
    void update(std::string text, const SkFont& font, text_wrap wrap,
                float wrap_width, float tab_stop_distance);

    const std::string& text() const { return text_; }
    std::size_t line_count() const { return line_count_; }
    text_line line(std::size_t index) const;
    float natural_width() const { return natural_width_; }
    // Largest unwrapped width of the first count paragraphs.
    float natural_width_of_paragraphs(std::size_t count) const;
    float content_width() const { return content_width_; }

    // Line holding the caret at a code point boundary. A wrap position
    // belongs to the line it starts.
    std::size_t line_at(std::size_t byte) const;
    // Horizontal caret position within its line.
    float x_at(std::size_t byte) const;
    // Nearest caret position of the line to x, measured within the line.
    std::size_t byte_at(std::size_t line, float x) const;

    // Calls f(blob, x) for every shaped, tab-free run of a line; blobs are
    // positioned from their x on the line's baseline.
    template <typename F>
    void for_each_run(std::size_t line, F&& f) const
    {
        const auto& owner = paragraphs_[paragraph_of_line(line)];
        for (const auto& run : owner.runs[line - owner.first_line])
        {
            if (run.blob)
            {
                f(*run.blob, run.x);
            }
        }
    }

private:
    struct shaped_run
    {
        sk_sp<SkTextBlob> blob;
        float x{};
    };

    struct paragraph
    {
        std::size_t start{};
        std::size_t first_line{};
        // Code point starts relative to start, followed by the length.
        std::vector<std::uint32_t> offsets;
        // Caret position of each offset within its line.
        std::vector<float> x;
        // Whether each offset starts a grapheme cluster (caret stops).
        std::vector<bool> graphemes;
        // Line ranges relative to start.
        std::vector<text_line> lines;
        // Shaped runs of each line.
        std::vector<std::vector<shaped_run>> runs;
        bool right_to_left{};
        float natural_width{};
        float content_width{};
    };

    static std::size_t index_of(const paragraph& owner, std::size_t offset);
    std::size_t paragraph_at(std::size_t byte) const;
    std::size_t paragraph_of_line(std::size_t line) const;
    paragraph layout_paragraph(std::size_t start, std::size_t end) const;
    void update_totals();

    std::string text_;
    SkFont font_;
    text_wrap wrap_{text_wrap::none};
    float wrap_width_{};
    float tab_stop_distance_{};
    bool valid_{};
    std::vector<paragraph> paragraphs_;
    std::size_t line_count_{};
    float natural_width_{};
    float content_width_{};
};

} // namespace circle::detail
