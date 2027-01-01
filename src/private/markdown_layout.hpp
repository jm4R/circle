#pragma once

#include "private/markdown_document.hpp"

#include <include/core/SkFont.h>
#include <include/core/SkRect.h>
#include <include/core/SkRefCnt.h>
#include <include/core/SkTextBlob.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace circle::detail {

// Colors are chosen while painting, so that a change of theme needs no layout.
enum class markdown_ink
{
    normal,
    muted,
    link,
    border,
    code_background,
    header_background,
    accent,
    on_accent,
};

struct markdown_font_request
{
    // Multiplies the size of ordinary text.
    float scale{1};
    bool bold{};
    bool italic{};
    bool code{};

    friend bool operator==(const markdown_font_request&,
                           const markdown_font_request&) = default;
};

// A filled or outlined rectangle.
struct markdown_box
{
    SkRect bounds;
    markdown_ink ink{};
    float radius{};
    float stroke{};
    // Only a check mark within the bounds.
    bool check{};
};

// Horizontal position in front of a byte of the text, where a selection can
// end.
struct markdown_caret
{
    std::size_t byte{};
    float x{};
};

struct markdown_text_piece
{
    sk_sp<SkTextBlob> blob;
    // Start of the text on its baseline.
    float x{};
    float baseline{};
    SkRect bounds;
    markdown_ink ink{markdown_ink::normal};
    bool strikeout{};
    // Index into links(), or -1.
    int link{-1};
    // In logical order, including the end. Empty outside text().
    std::vector<markdown_caret> carets;
};

// One line of selectable text.
struct markdown_line
{
    // Bytes of text(), without the spaces a wrapped line ends with.
    std::size_t begin{};
    std::size_t end{};
    float top{};
    float bottom{};
    float left{};
    // Where a point belongs to the line: a cell of a table covers all of its
    // row, and other text the width it may take.
    SkRect area;
    // Range in the texts of the section.
    std::size_t first_piece{};
    std::size_t last_piece{};
};

// What a top-level block paints, in document order from top to bottom.
struct markdown_section
{
    float top{};
    float bottom{};
    std::vector<markdown_box> boxes;
    std::vector<markdown_text_piece> texts;
    std::vector<markdown_line> lines;
    // Bytes of text().
    std::size_t begin{};
    std::size_t end{};
};

struct markdown_heading_place
{
    std::string text;
    std::string anchor;
    int level{};
    float y{};
};

// Arranges a parsed document. Shaping depends only on the document and the
// fonts, so set_width() is much cheaper than set_document().
class markdown_layout
{
public:
    using font_source = std::function<SkFont(const markdown_font_request&)>;

    markdown_layout();
    ~markdown_layout();

    void set_document(std::vector<markdown_block> document,
                      const font_source& fonts);
    // Zero or less lays the document out without wrapping.
    void set_width(float width);

    float height() const { return height_; }
    // Width of the document without wrapping.
    float natural_width() const { return natural_width_; }
    const std::vector<markdown_section>& sections() const { return sections_; }
    const std::vector<std::string>& links() const { return links_; }
    const std::vector<markdown_heading_place>& headings() const
    {
        return headings_;
    }

    // The document without formatting, as it is selected and copied. A line
    // break separates blocks and rows, and a tab the cells of a row. Numbers
    // and bullets of lists are not part of it.
    const std::string& text() const { return text_; }
    // Byte of text() next to a point, which may lie outside the document.
    std::size_t byte_at(float x, float y) const;
    // Rectangles behind the bytes [begin, end) of text() within a section.
    std::vector<SkRect> selection(const markdown_section& section,
                                  std::size_t begin, std::size_t end) const;

    // Index into links() at a point, or -1.
    int link_at(float x, float y) const;

private:
    struct prepared_block;
    class preparation;
    class arrangement;

    std::vector<prepared_block> blocks_;
    std::vector<std::string> links_;
    std::string text_;
    std::vector<markdown_section> sections_;
    std::vector<markdown_heading_place> headings_;
    float em_{};
    float line_height_{};
    float height_{};
    float natural_width_{};
};

} // namespace circle::detail
