#pragma once

#include <include/core/SkFont.h>
#include <include/core/SkRefCnt.h>
#include <include/core/SkTextBlob.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace circle::detail {

// A single shaped line of text: glyphs in visual order and the caret
// position of every code point boundary in logical order.
struct shaped_line
{
    // Glyphs positioned from x = 0 on baseline y = 0; null for empty text.
    sk_sp<SkTextBlob> blob;
    float width{};
    // carets[i] is the caret x before the i-th code point; the last entry
    // is the caret after the text. Positions need not grow monotonically in
    // bidirectional text.
    std::vector<float> carets;
};

// Code unit flags of segment_text().
enum text_segment_flag : std::uint8_t
{
    grapheme_start = 1,
    // A line may break before this code unit.
    break_opportunity = 2,
    whitespace = 4,
};

// True when HarfBuzz shaping, font fallback and ICU segmentation are built
// in; otherwise every function below uses font glyph advances and simple
// code-point rules.
bool text_shaping_available();

// Simple upper-case mapping of a code point; unchanged without ICU.
std::uint32_t upper_case(std::uint32_t code_point);

// Paragraph direction from the first strong character (Unicode rule P2).
bool is_right_to_left(std::string_view text);

// Shapes and reorders one line; right_to_left is its paragraph direction.
shaped_line shape_line(std::string_view text, const SkFont& font,
                       bool right_to_left);

// Shapes one line of a control's label in its own direction. Controls measure
// and paint the same label repeatedly, so results are kept in a bounded
// per-thread cache keyed by font and text.
std::shared_ptr<const shaped_line> shape_label(std::string_view text,
                                               const SkFont& font);

// Logical advance of each code point; a glyph cluster's advance belongs to
// its first code point and the rest of the cluster gets zero.
std::vector<float> code_point_advances(std::string_view text,
                                       const SkFont& font);

enum class text_elide
{
    left,
    right,
    middle,
};

// The ellipsis character, or three dots when the font cannot show it.
std::string ellipsis_for(const SkFont& font);

struct elided_text
{
    std::string text;
    // Bytes of the original kept before the ellipsis.
    std::size_t prefix{};
};

// Replaces the part of a single line that exceeds width by an ellipsis, like
// QTextEngine::elidedText: text that fits is kept, and without room for the
// ellipsis itself the result is empty. Tabs work as in text_layout.
elided_text elide_text(std::string_view text, const SkFont& font, float width,
                       text_elide mode, float tab_stop_distance = 0);

// Whether content is wider than the space, ignoring rounding errors of a
// width derived from the same measurement.
bool exceeds_width(float content, float width);

// Glyphs of a whole paragraph in logical run order, for cutting lines out of
// one shaping pass. Only paragraphs without right-to-left text qualify: their
// glyph order is already visual.
struct shaped_paragraph
{
    struct run
    {
        SkFont font;
        std::vector<SkGlyphID> glyphs;
        std::vector<SkPoint> positions;
        // Byte offset in the paragraph of the cluster producing each glyph.
        std::vector<std::uint32_t> clusters;
        float end{};
    };

    std::vector<run> runs;
    float width{};
};

bool contains_right_to_left(std::string_view text);

// Shapes a left-to-right paragraph once; empty runs without shaping support.
// Results are kept in a bounded per-thread cache keyed by font and text, so
// re-wrapping or repeated paragraphs do not shape again.
std::shared_ptr<const shaped_paragraph> shape_paragraph(std::string_view text,
                                                        const SkFont& font);

// Logical advance of each code point of the paragraph, like
// code_point_advances().
std::vector<float> code_point_advances(const shaped_paragraph& paragraph,
                                       std::string_view text);

// The bytes [begin, end) of a shaped left-to-right paragraph as a line.
shaped_line cut_line(const shaped_paragraph& paragraph, std::string_view text,
                     std::size_t begin, std::size_t end);

// Flags for every byte offset of text plus one past its end. Only offsets
// at code point boundaries carry flags.
std::vector<std::uint8_t> segment_text(std::string_view text);
// Grapheme cluster boundary after/before a byte offset, found by segmenting
// a bounded window around it. Returns the text size or 0 at the ends.
std::size_t next_grapheme(std::string_view text, std::size_t offset);
std::size_t previous_grapheme(std::string_view text, std::size_t offset);

// segment_text() without its ASCII fast path, for verifying that path.
std::vector<std::uint8_t> segment_text_with_unicode(std::string_view text);

} // namespace circle::detail
