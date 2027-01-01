#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace circle::detail {

enum class markdown_style : std::uint8_t
{
    none = 0,
    bold = 1,
    italic = 2,
    code = 4,
    strikeout = 8,
};

constexpr markdown_style operator|(markdown_style a, markdown_style b)
{
    return static_cast<markdown_style>(static_cast<std::uint8_t>(a) |
                                       static_cast<std::uint8_t>(b));
}
constexpr bool has_style(markdown_style value, markdown_style flag)
{
    return (static_cast<std::uint8_t>(value) &
            static_cast<std::uint8_t>(flag)) != 0;
}

// Text of one style; "\n" is a line break.
struct markdown_span
{
    std::string text;
    markdown_style style{markdown_style::none};
    // Target of the link around the text, empty outside links.
    std::string link;

    friend bool operator==(const markdown_span&,
                           const markdown_span&) = default;
};

using markdown_inlines = std::vector<markdown_span>;

enum class markdown_block_type
{
    paragraph,
    heading,
    code,
    quote,
    list,
    list_item,
    table,
    rule,
};

enum class markdown_alignment
{
    automatic,
    left,
    center,
    right,
};

struct markdown_block
{
    markdown_block_type type{markdown_block_type::paragraph};
    // Of a paragraph or heading.
    markdown_inlines content;
    // Text of a code block, without the last line break.
    std::string code;
    // First word after the opening fence of a code block.
    std::string language;
    // 1 to 6 of a heading.
    int level{};
    // List: numbered from start, and without space between its items if tight.
    bool ordered{};
    int start{1};
    bool tight{true};
    // List item with a check box.
    bool task{};
    bool checked{};
    // Of a quote, list or list item.
    std::vector<markdown_block> children;
    // Rows of a table; the first one is the header. All are equally long.
    std::vector<std::vector<markdown_inlines>> rows;
    std::vector<markdown_alignment> alignments;
};

// Parses CommonMark with the tables, strikethrough, task lists and bare URLs of
// GitHub. HTML tags and comments are left out, keeping the text between tags,
// and images are replaced by their description.
std::vector<markdown_block> parse_markdown(std::string_view source);

std::string plain_text(const markdown_inlines& content);

// Names of headings for links like "#a-heading", as GitHub forms them; the
// caller numbers the ones that repeat.
std::string markdown_anchor(std::string_view heading);

} // namespace circle::detail
