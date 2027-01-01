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
};

// What a top-level block paints, in document order from top to bottom.
struct markdown_section
{
    float top{};
    float bottom{};
    std::vector<markdown_box> boxes;
    std::vector<markdown_text_piece> texts;
    // Without formatting, for accessibility.
    std::string text;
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

    // Index into links() at a point, or -1.
    int link_at(float x, float y) const;

private:
    struct prepared_block;
    class preparation;
    class arrangement;

    std::vector<prepared_block> blocks_;
    std::vector<std::string> links_;
    std::vector<markdown_section> sections_;
    std::vector<markdown_heading_place> headings_;
    float em_{};
    float line_height_{};
    float height_{};
    float natural_width_{};
};

} // namespace circle::detail
