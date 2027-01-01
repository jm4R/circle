#include "private/markdown_layout.hpp"

#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <include/core/SkFontMetrics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <utility>

namespace circle::detail {

namespace {

constexpr float unlimited = std::numeric_limits<float>::infinity();
constexpr std::array<float, 6> heading_scales{1.9f, 1.5f, 1.25f,
                                              1.1f, 1.0f, 0.9f};
constexpr float code_scale = 0.92f;
constexpr float text_line_spacing = 1.2f;
constexpr float code_line_spacing = 1.2f;
// Space within the box around code, at both of its ends.
constexpr float box_padding = 4;
constexpr std::size_t tab_columns = 4;
constexpr std::size_t outside_text = static_cast<std::size_t>(-1);

struct line_range
{
    // Code points of the line, and the end without spaces that hang over.
    std::size_t begin{};
    std::size_t end{};
    std::size_t visible_end{};
    float width{};
};

} // namespace

// Text with its shaping done, ready to be broken into lines of any width.
class markdown_rich_text
{
public:
    void add(std::string_view text, const SkFont& font, markdown_ink ink,
             bool boxed = false, bool strikeout = false, int link = -1)
    {
        while (!text.empty())
        {
            const auto end = std::min(text.find_first_of(boxed ? "\n" : "\n\t"),
                                      text.size());
            add_run(text.substr(0, end), font, ink, boxed, strikeout, link);
            text.remove_prefix(end);
            if (text.empty())
            {
                break;
            }
            if (text[0] == '\t')
            {
                add_run("\t", font, ink, boxed, strikeout, link);
            }
            else
            {
                text_ += '\n';
            }
            text.remove_prefix(1);
        }
    }

    const std::string& text() const { return text_; }
    // Place of this text in the text of the document.
    void set_document_offset(std::size_t offset) { document_offset_ = offset; }

    // Measures the text; base is the font that gives lines their least height.
    void prepare(const SkFont& base, float line_spacing)
    {
        metrics_of(base, ascent_, descent_);
        line_spacing_ = line_spacing;
        right_to_left_ = is_right_to_left(text_);
        flags_ = segment_text(text_);
        advances_.reserve(text_.size());
        auto run = runs_.begin();
        for (std::size_t at = 0; at < text_.size();)
        {
            if (run != runs_.end() && run->begin == at)
            {
                append(*run);
                at = run->end;
                ++run;
                continue;
            }
            offsets_.push_back(at);
            advances_.push_back(0);
            ++at;
        }
        offsets_.push_back(text_.size());
        for (const auto& line : break_lines(unlimited))
        {
            natural_width_ = std::max(natural_width_, line.width);
        }
        float word = 0;
        for (std::size_t i = 0; i < advances_.size(); ++i)
        {
            const bool separate = flag(i, break_opportunity) || is_break(i);
            word = separate ? 0 : word;
            word += is_space(i) ? 0 : advances_[i];
            longest_word_ = std::max(longest_word_, word);
        }
    }

    float natural_width() const { return natural_width_; }
    float longest_word() const { return longest_word_; }

    // Adds the lines to the section and returns the y below them.
    float arrange(markdown_section& out, float x, float y, float width,
                  markdown_alignment alignment) const
    {
        for (const auto& line : break_lines(width))
        {
            float ascent = ascent_;
            float descent = descent_;
            for_each_part(line, [&](const run& value, auto, auto) {
                ascent = std::max(ascent, value.ascent);
                descent = std::max(descent, value.descent);
            });
            const float natural = std::ceil(ascent + descent);
            const float height = std::ceil(natural * line_spacing_);
            const float baseline =
                std::round(y + (height - natural) / 2 + ascent);
            const float rest =
                std::isfinite(width) ? std::max(0.f, width - line.width) : 0;
            const bool at_right =
                alignment == markdown_alignment::right ||
                (alignment == markdown_alignment::automatic && right_to_left_);
            const float offset = at_right ? rest
                                 : alignment == markdown_alignment::center
                                     ? rest / 2
                                     : 0;
            const auto pieces = out.texts.size();
            add_line(out, line, x + offset, baseline);
            if (document_offset_ != outside_text)
            {
                out.lines.push_back(
                    {document_offset_ + offsets_[line.begin],
                     document_offset_ + offsets_[line.visible_end], y,
                     y + height, x + offset,
                     SkRect::MakeLTRB(
                         x, y, x + (std::isfinite(width) ? width : line.width),
                         y + height),
                     pieces, out.texts.size()});
            }
            y += height;
        }
        return y;
    }

private:
    struct run
    {
        std::size_t begin{};
        std::size_t end{};
        SkFont font;
        float ascent{};
        float descent{};
        // Without glyphs where the lines have to be shaped one by one.
        std::shared_ptr<const shaped_paragraph> shaped;
        // Of a run that is a tab.
        float tab_width{};
        markdown_ink ink{};
        bool boxed{};
        bool strikeout{};
        int link{-1};
    };

    static void metrics_of(const SkFont& font, float& ascent, float& descent)
    {
        SkFontMetrics metrics;
        font.getMetrics(&metrics);
        ascent = -metrics.fAscent;
        descent = metrics.fDescent;
    }

    void add_run(std::string_view text, const SkFont& font, markdown_ink ink,
                 bool boxed, bool strikeout, int link)
    {
        if (text.empty())
        {
            return;
        }
        auto& value = runs_.emplace_back();
        value.begin = text_.size();
        text_ += text;
        value.end = text_.size();
        value.font = font;
        value.ink = ink;
        value.boxed = boxed;
        value.strikeout = strikeout;
        value.link = link;
        metrics_of(font, value.ascent, value.descent);
    }

    std::string_view text_of(const run& value) const
    {
        return std::string_view{text_}.substr(value.begin,
                                              value.end - value.begin);
    }

    void append(run& value)
    {
        const auto text = text_of(value);
        if (text == "\t")
        {
            value.tab_width = tab_width(value);
            offsets_.push_back(value.begin);
            advances_.push_back(value.tab_width);
            return;
        }
        if (!right_to_left_ && !contains_right_to_left(text))
        {
            value.shaped = shape_paragraph(text, value.font);
        }
        if (value.shaped && value.shaped->runs.empty())
        {
            value.shaped.reset();
        }
        const auto advances = value.shaped
                                  ? code_point_advances(*value.shaped, text)
                                  : code_point_advances(text, value.font);
        std::size_t index = 0;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80 || i == 0)
            {
                offsets_.push_back(value.begin + i);
                advances_.push_back(index < advances.size() ? advances[index]
                                                            : 0);
                ++index;
            }
        }
        if (value.boxed)
        {
            advances_[advances_.size() - index] += box_padding;
            advances_.back() += box_padding;
        }
    }

    // Up to the next multiple of four letters in the line.
    float tab_width(const run& value) const
    {
        std::size_t column = 0;
        for (auto i = offsets_.size(); i > 0 && !is_break(i - 1); --i)
        {
            const bool tab = text_[offsets_[i - 1]] == '\t';
            if (tab)
            {
                break;
            }
            ++column;
        }
        return static_cast<float>(tab_columns - column % tab_columns) *
               value.font.measureText(" ", 1, SkTextEncoding::kUTF8);
    }

    bool flag(std::size_t index, text_segment_flag value) const
    {
        return (flags_[offsets_[index]] & value) != 0;
    }

    bool is_space(std::size_t index) const
    {
        return flag(index, whitespace) || text_[offsets_[index]] == '\t';
    }

    bool is_break(std::size_t index) const
    {
        return text_[offsets_[index]] == '\n';
    }

    std::vector<line_range> break_lines(float width) const
    {
        std::vector<line_range> lines;
        const auto count = advances_.size();
        std::size_t begin = 0;
        std::size_t opportunity = 0;
        std::size_t visible_end = 0;
        float x = 0;
        float visible_width = 0;
        const auto finish = [&](std::size_t end) {
            lines.push_back(
                {begin, end, std::max(begin, visible_end), visible_width});
        };
        const auto start = [&](std::size_t at) {
            begin = opportunity = visible_end = at;
            x = visible_width = 0;
        };
        for (std::size_t i = 0; i < count; ++i)
        {
            if (is_break(i))
            {
                finish(i);
                start(i + 1);
                continue;
            }
            if (i > begin && flag(i, break_opportunity))
            {
                opportunity = i;
            }
            if (!is_space(i))
            {
                if (i > begin && exceeds_width(x + advances_[i], width))
                {
                    auto at = opportunity;
                    for (at = at > begin ? at : i;
                         at > begin && !flag(at, grapheme_start); --at)
                    {
                    }
                    if (at > begin)
                    {
                        measure(begin, at, visible_end, visible_width);
                        finish(at);
                        start(at);
                        i = at - 1;
                        continue;
                    }
                }
                visible_end = i + 1;
                visible_width = x + advances_[i];
            }
            x += advances_[i];
        }
        finish(count);
        return lines;
    }

    // Extent of the code points [begin, end) without the spaces at the end.
    void measure(std::size_t begin, std::size_t end, std::size_t& visible_end,
                 float& visible_width) const
    {
        while (end > begin && is_space(end - 1))
        {
            --end;
        }
        visible_end = end;
        visible_width = std::accumulate(
            advances_.begin() + static_cast<std::ptrdiff_t>(begin),
            advances_.begin() + static_cast<std::ptrdiff_t>(end), 0.0f);
    }

    // Calls f(run, begin, end) with the bytes of every run within the line.
    template <typename F>
    void for_each_part(const line_range& line, F&& f) const
    {
        const auto begin = offsets_[line.begin];
        const auto end = offsets_[line.visible_end];
        auto value = std::partition_point(
            runs_.begin(), runs_.end(),
            [&](const run& candidate) { return candidate.end <= begin; });
        for (; value != runs_.end() && value->begin < end; ++value)
        {
            f(*value, std::max(begin, value->begin), std::min(end, value->end));
        }
    }

    void add_line(markdown_section& out, const line_range& line, float x,
                  float baseline) const
    {
        float left = x;
        float right = x + line.width;
        for_each_part(line, [&](const run& value, std::size_t begin,
                                std::size_t end) {
            auto shaped =
                value.tab_width > 0
                    ? shaped_line{{}, value.tab_width, {0, value.tab_width}}
                : value.shaped
                    ? cut_line(*value.shaped, text_of(value),
                               begin - value.begin, end - value.begin)
                    : shape_line(
                          std::string_view{text_}.substr(begin, end - begin),
                          value.font, right_to_left_);
            const float before =
                value.boxed && begin == value.begin ? box_padding : 0;
            const float after =
                value.boxed && end == value.end ? box_padding : 0;
            const float advance = before + shaped.width + after;
            // The runs of right-to-left text follow each other leftwards.
            right -= right_to_left_ ? advance : 0;
            const float box_start = right_to_left_ ? right : left;
            left += right_to_left_ ? 0 : advance;
            const float start = box_start + before;
            const auto bounds = SkRect::MakeLTRB(start, baseline - value.ascent,
                                                 start + shaped.width,
                                                 baseline + value.descent);
            if (value.boxed)
            {
                out.boxes.push_back(
                    {SkRect::MakeLTRB(box_start, bounds.fTop - 1,
                                      box_start + advance, bounds.fBottom + 1),
                     markdown_ink::code_background, 4});
            }
            out.texts.push_back({std::move(shaped.blob), start, baseline,
                                 bounds, value.ink, value.strikeout, value.link,
                                 carets(shaped.carets, begin, end, start)});
        });
    }

    std::vector<markdown_caret> carets(const std::vector<float>& shaped,
                                       std::size_t begin, std::size_t end,
                                       float x) const
    {
        std::vector<markdown_caret> result;
        if (document_offset_ == outside_text)
        {
            return result;
        }
        auto index = static_cast<std::size_t>(
            std::lower_bound(offsets_.begin(), offsets_.end(), begin) -
            offsets_.begin());
        for (const float caret : shaped)
        {
            if (index >= offsets_.size() || offsets_[index] > end)
            {
                break;
            }
            if (flag(index, grapheme_start) || offsets_[index] == end)
            {
                result.push_back(
                    {document_offset_ + offsets_[index], x + caret});
            }
            ++index;
        }
        return result;
    }

    std::string text_;
    std::vector<run> runs_;
    // Byte of every code point, followed by the size.
    std::vector<std::size_t> offsets_;
    std::vector<float> advances_;
    std::vector<std::uint8_t> flags_;
    std::size_t document_offset_{outside_text};
    bool right_to_left_{};
    float ascent_{};
    float descent_{};
    float line_spacing_{1};
    float natural_width_{};
    float longest_word_{};
};

struct markdown_layout::prepared_block
{
    markdown_block_type type{};
    int level{};
    bool ordered{};
    bool tight{};
    bool task{};
    bool checked{};
    std::string anchor;
    // Bytes of the document's text.
    std::size_t begin{};
    std::size_t end{};
    // Text of a paragraph, heading or code block, or the number of a list item.
    markdown_rich_text text;
    std::vector<prepared_block> children;
    std::vector<std::vector<markdown_rich_text>> rows;
    std::vector<markdown_alignment> alignments;
};

// Shapes the text of a document.
class markdown_layout::preparation
{
public:
    preparation(markdown_layout& owner, const font_source& fonts)
        : owner_{owner}, fonts_{fonts}
    {
    }

    std::vector<prepared_block>
        blocks(const std::vector<markdown_block>& source, markdown_ink ink)
    {
        std::vector<prepared_block> result;
        result.reserve(source.size());
        for (const auto& value : source)
        {
            result.push_back(block(value, ink));
        }
        return result;
    }

private:
    const SkFont& font(float scale, bool bold, bool italic, bool code)
    {
        const markdown_font_request request{scale, bold, italic, code};
        const auto found = std::find_if(
            known_fonts_.begin(), known_fonts_.end(),
            [&](const auto& entry) { return entry.first == request; });
        if (found != known_fonts_.end())
        {
            return *found->second;
        }
        known_fonts_.emplace_back(request,
                                  std::make_unique<SkFont>(fonts_(request)));
        return *known_fonts_.back().second;
    }

    int link_index(const std::string& target)
    {
        if (target.empty())
        {
            return -1;
        }
        // Neighbouring spans of one link share its entry.
        if (owner_.links_.empty() || owner_.links_.back() != target)
        {
            owner_.links_.push_back(target);
        }
        return static_cast<int>(owner_.links_.size()) - 1;
    }

    markdown_rich_text inlines(const markdown_inlines& content, float scale,
                               bool bold, markdown_ink ink)
    {
        markdown_rich_text result;
        for (const auto& span : content)
        {
            const bool code = has_style(span.style, markdown_style::code);
            const int link = link_index(span.link);
            result.add(span.text,
                       font(scale * (code ? code_scale : 1),
                            bold || has_style(span.style, markdown_style::bold),
                            has_style(span.style, markdown_style::italic),
                            code),
                       link < 0 ? ink : markdown_ink::link, code,
                       has_style(span.style, markdown_style::strikeout), link);
        }
        result.prepare(font(scale, bold, false, false), text_line_spacing);
        return result;
    }

    // Appends the text to that of the document.
    void place(markdown_rich_text& value, char separator)
    {
        auto& document = owner_.text_;
        if (!document.empty())
        {
            document += separator;
        }
        value.set_document_offset(document.size());
        document += value.text();
    }

    prepared_block block(const markdown_block& source, markdown_ink ink)
    {
        prepared_block result;
        const auto before = owner_.text_.size();
        result.type = source.type;
        result.level = source.level;
        result.ordered = source.ordered;
        result.tight = source.tight;
        result.task = source.task;
        result.checked = source.checked;
        result.alignments = source.alignments;
        switch (source.type)
        {
        case markdown_block_type::heading:
            result.text = inlines(
                source.content,
                heading_scales[static_cast<std::size_t>(source.level - 1)],
                true, ink);
            place(result.text, '\n');
            result.anchor = unique_anchor(result.text.text());
            break;
        case markdown_block_type::paragraph:
            result.text = inlines(source.content, 1, false, ink);
            place(result.text, '\n');
            break;
        case markdown_block_type::code:
        {
            const auto& code = font(code_scale, false, false, true);
            result.text.add(source.code, code, ink);
            result.text.prepare(code, code_line_spacing);
            place(result.text, '\n');
            break;
        }
        case markdown_block_type::quote:
            result.children = blocks(source.children, markdown_ink::muted);
            break;
        case markdown_block_type::list:
            result.children = blocks(source.children, ink);
            if (source.ordered)
            {
                number_items(result, source.start, ink);
            }
            break;
        case markdown_block_type::list_item:
            result.children = blocks(source.children, ink);
            break;
        case markdown_block_type::table:
            for (const auto& row : source.rows)
            {
                auto& cells = result.rows.emplace_back();
                for (const auto& cell : row)
                {
                    cells.push_back(
                        inlines(cell, 1, result.rows.size() == 1, ink));
                    place(cells.back(), cells.size() == 1 ? '\n' : '\t');
                }
            }
            break;
        case markdown_block_type::rule:
            break;
        }
        // Without the separator in front.
        result.end = owner_.text_.size();
        result.begin = std::min(before + (before > 0 ? 1 : 0), result.end);
        return result;
    }

    void number_items(prepared_block& list, int start, markdown_ink ink)
    {
        const auto& plain = font(1, false, false, false);
        for (auto& item : list.children)
        {
            item.text.add(std::to_string(start++) + '.', plain, ink);
            item.text.prepare(plain, text_line_spacing);
        }
    }

    std::string unique_anchor(const std::string& heading)
    {
        auto result = markdown_anchor(heading);
        const auto repeated = anchors_[result]++;
        return repeated ? result + '-' + std::to_string(repeated) : result;
    }

    markdown_layout& owner_;
    const font_source& fonts_;
    std::vector<std::pair<markdown_font_request, std::unique_ptr<SkFont>>>
        known_fonts_;
    std::map<std::string, int> anchors_;
};

// Places the blocks for one width.
class markdown_layout::arrangement
{
public:
    explicit arrangement(markdown_layout& owner) : owner_{owner}, em_{owner.em_}
    {
    }

    void run(float width)
    {
        float y = 0;
        const prepared_block* before = nullptr;
        for (const auto& value : owner_.blocks_)
        {
            y += before ? gap(*before, value) : 0;
            auto& section = owner_.sections_.emplace_back();
            section.top = y;
            section.begin = value.begin;
            section.end = value.end;
            y = place(section, value, 0, y, width);
            section.bottom = y;
            before = &value;
        }
        owner_.height_ = y;
    }

    float natural_width(const prepared_block& value) const
    {
        switch (value.type)
        {
        case markdown_block_type::paragraph:
        case markdown_block_type::heading:
            return value.text.natural_width();
        case markdown_block_type::code:
            return value.text.natural_width() + 2 * code_padding();
        case markdown_block_type::table:
        {
            const auto columns = column_widths(value, unlimited);
            return std::accumulate(columns.begin(), columns.end(), 1.0f);
        }
        case markdown_block_type::rule:
            return 0;
        case markdown_block_type::quote:
        case markdown_block_type::list:
        case markdown_block_type::list_item:
            break;
        }
        float result = 0;
        for (const auto& child : value.children)
        {
            result = std::max(result, natural_width(child));
        }
        return result +
               (value.type == markdown_block_type::quote  ? quote_indent()
                : value.type == markdown_block_type::list ? list_indent(value)
                                                          : 0);
    }

private:
    float scaled(float factor) const { return std::round(em_ * factor); }
    float code_padding() const { return scaled(0.75f); }
    float quote_indent() const { return scaled(1.1f); }
    float cell_padding() const { return scaled(0.65f); }

    float list_indent(const prepared_block& list) const
    {
        float number = 0;
        for (const auto& item : list.children)
        {
            number = std::max(number, item.text.natural_width());
        }
        return std::max(scaled(1.7f), std::ceil(number) + scaled(0.9f));
    }

    float gap(const prepared_block& above, const prepared_block& below) const
    {
        if (below.type == markdown_block_type::heading)
        {
            return scaled(above.type == markdown_block_type::heading ? 0.9f
                                                                     : 1.5f);
        }
        return scaled(0.85f);
    }

    float place_all(markdown_section& out,
                    const std::vector<prepared_block>& blocks, float x, float y,
                    float width, bool tight = false)
    {
        const prepared_block* before = nullptr;
        for (const auto& value : blocks)
        {
            if (before)
            {
                y += tight ? scaled(0.25f) : gap(*before, value);
            }
            y = place(out, value, x, y, width);
            before = &value;
        }
        return y;
    }

    // Returns the y below the block.
    float place(markdown_section& out, const prepared_block& value, float x,
                float y, float width)
    {
        switch (value.type)
        {
        case markdown_block_type::paragraph:
            return value.text.arrange(out, x, y, width,
                                      markdown_alignment::automatic);
        case markdown_block_type::heading:
            return place_heading(out, value, x, y, width);
        case markdown_block_type::code:
        {
            const float padding = code_padding();
            const auto box = out.boxes.size();
            out.boxes.emplace_back();
            const float bottom =
                value.text.arrange(out, x + padding, y + padding,
                                   std::max(1.f, width - 2 * padding),
                                   markdown_alignment::left) +
                padding;
            out.boxes[box] = {
                SkRect::MakeLTRB(x, y, x + finite(width, value), bottom),
                markdown_ink::code_background, 6};
            return bottom;
        }
        case markdown_block_type::quote:
        {
            const float indent = quote_indent();
            const float bottom =
                std::max(place_all(out, value.children, x + indent, y,
                                   std::max(1.f, width - indent)),
                         y + em_);
            out.boxes.push_back({SkRect::MakeLTRB(x, y, x + 3, bottom),
                                 markdown_ink::border, 1.5f});
            return bottom;
        }
        case markdown_block_type::list:
            return place_list(out, value, x, y, width);
        case markdown_block_type::table:
            return place_table(out, value, x, y, width);
        case markdown_block_type::rule:
            out.boxes.push_back(
                {SkRect::MakeXYWH(x, y + scaled(0.4f), finite(width, value), 1),
                 markdown_ink::border});
            return y + 2 * scaled(0.4f) + 1;
        case markdown_block_type::list_item:
            break;
        }
        return y;
    }

    float finite(float width, const prepared_block& value) const
    {
        return std::isfinite(width)
                   ? width
                   : std::max(owner_.natural_width_, natural_width(value));
    }

    float place_heading(markdown_section& out, const prepared_block& value,
                        float x, float y, float width)
    {
        owner_.headings_.push_back(
            {value.text.text(), value.anchor, value.level, y});
        y = value.text.arrange(out, x, y, width, markdown_alignment::automatic);
        if (value.level <= 2)
        {
            y += scaled(0.3f);
            out.boxes.push_back(
                {SkRect::MakeXYWH(x, y, finite(width, value), 1),
                 markdown_ink::border});
            ++y;
        }
        return y;
    }

    float place_list(markdown_section& out, const prepared_block& list, float x,
                     float y, float width)
    {
        const float indent = list_indent(list);
        bool first = true;
        for (const auto& item : list.children)
        {
            y += first ? 0 : scaled(list.tight ? 0.25f : 0.85f);
            first = false;
            const float line = owner_.line_height_;
            if (item.task)
            {
                add_check_box(out, x + indent - scaled(1.4f), y + line / 2,
                              item.checked);
            }
            else if (list.ordered)
            {
                const float number = item.text.natural_width();
                item.text.arrange(out, x + indent - scaled(0.45f) - number, y,
                                  unlimited, markdown_alignment::left);
            }
            else
            {
                const float radius = std::max(2.f, std::round(em_ * 0.18f));
                const float center = x + indent - scaled(0.8f);
                out.boxes.push_back(
                    {SkRect::MakeXYWH(center - radius,
                                      std::round(y + line / 2 - radius),
                                      2 * radius, 2 * radius),
                     markdown_ink::muted, radius});
            }
            y = std::max(y + line,
                         place_all(out, item.children, x + indent, y,
                                   std::max(1.f, width - indent), list.tight));
        }
        return y;
    }

    void add_check_box(markdown_section& out, float x, float center,
                       bool checked) const
    {
        const float size = scaled(0.95f);
        const auto bounds =
            SkRect::MakeXYWH(x, std::round(center - size / 2), size, size);
        if (checked)
        {
            out.boxes.push_back({bounds, markdown_ink::accent, 3});
            out.boxes.push_back({bounds, markdown_ink::on_accent, 0, 0, true});
        }
        else
        {
            out.boxes.push_back(
                {bounds.makeInset(0.5f, 0.5f), markdown_ink::muted, 3, 1});
        }
    }

    // Widths with padding and the line before each column. Columns that are
    // narrower than an equal share keep their width, and the others divide the
    // rest in proportion to their text, but no narrower than their longest word
    // where that is possible.
    std::vector<float> column_widths(const prepared_block& table,
                                     float width) const
    {
        const auto count = table.alignments.size();
        const float extra = 2 * cell_padding() + 1;
        std::vector<float> natural(count, extra);
        std::vector<float> least(count, extra);
        for (const auto& row : table.rows)
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                natural[i] = std::max(
                    natural[i], std::ceil(row[i].natural_width()) + extra);
                least[i] = std::max(least[i],
                                    std::ceil(row[i].longest_word()) + extra);
            }
        }
        const float available = width - 1;
        if (std::accumulate(natural.begin(), natural.end(), 0.0f) <= available)
        {
            return natural;
        }
        const float least_sum =
            std::accumulate(least.begin(), least.end(), 0.f);
        if (least_sum >= available)
        {
            for (auto& value : least)
            {
                value = std::max(extra + 1,
                                 std::floor(value * available / least_sum));
            }
            return least;
        }
        std::vector<float> result(count, 0);
        float rest = available;
        float wanted = std::accumulate(natural.begin(), natural.end(), 0.0f);
        for (bool settled = false; !settled;)
        {
            settled = true;
            const float factor = rest / std::max(1.f, wanted);
            const auto open = static_cast<float>(
                std::count(result.begin(), result.end(), 0.0f));
            const float share = rest / std::max(1.f, open);
            for (std::size_t i = 0; i < count; ++i)
            {
                if (result[i] > 0)
                {
                    continue;
                }
                const float fixed = natural[i] <= share ? natural[i]
                                    : natural[i] * factor < least[i] ? least[i]
                                                                     : 0;
                if (fixed > 0)
                {
                    result[i] = fixed;
                    rest -= fixed;
                    wanted -= natural[i];
                    settled = false;
                    break;
                }
            }
        }
        for (std::size_t i = 0; i < count; ++i)
        {
            if (result[i] == 0)
            {
                result[i] =
                    std::floor(natural[i] * rest / std::max(1.f, wanted));
            }
        }
        return result;
    }

    float place_table(markdown_section& out, const prepared_block& table,
                      float x, float y, float width)
    {
        const auto columns = column_widths(table, width);
        const float right =
            x + std::accumulate(columns.begin(), columns.end(), 0.0f) + 1;
        const float top = y;
        const float padding = cell_padding();
        const float vertical = scaled(0.35f);
        const auto line = [&](float left, float line_top, float line_right,
                              float bottom) {
            out.boxes.push_back(
                {SkRect::MakeLTRB(left, line_top, line_right, bottom),
                 markdown_ink::border});
        };
        bool header = true;
        for (const auto& row : table.rows)
        {
            const auto background = out.boxes.size();
            std::vector<std::size_t> cell_lines;
            if (header)
            {
                out.boxes.emplace_back();
            }
            line(x, y, right, y + 1);
            float left = x + 1;
            float bottom = y;
            for (std::size_t i = 0; i < columns.size(); ++i)
            {
                cell_lines.push_back(out.lines.size());
                bottom = std::max(bottom,
                                  row[i].arrange(out, left + padding,
                                                 y + 1 + vertical,
                                                 columns[i] - 2 * padding - 1,
                                                 table.alignments[i]));
                left += columns[i];
            }
            bottom += vertical;
            cell_lines.push_back(out.lines.size());
            for (std::size_t i = 0; i < columns.size(); ++i)
            {
                out.lines[cell_lines[i]].area.fTop = y;
                out.lines[cell_lines[i + 1] - 1].area.fBottom = bottom;
            }
            if (header)
            {
                out.boxes[background] = {SkRect::MakeLTRB(x, y, right, bottom),
                                         markdown_ink::header_background};
                header = false;
            }
            y = bottom;
        }
        line(x, y, right, y + 1);
        ++y;
        float left = x;
        line(left, top, left + 1, y);
        for (const float column : columns)
        {
            left += column;
            line(left, top, left + 1, y);
        }
        return y;
    }

    markdown_layout& owner_;
    float em_;
};

markdown_layout::markdown_layout() = default;
markdown_layout::~markdown_layout() = default;

void markdown_layout::set_document(std::vector<markdown_block> document,
                                   const font_source& fonts)
{
    links_.clear();
    text_.clear();
    const auto base = fonts(markdown_font_request{});
    em_ = base.getSize();
    SkFontMetrics metrics;
    base.getMetrics(&metrics);
    line_height_ = std::ceil(std::ceil(metrics.fDescent - metrics.fAscent) *
                             text_line_spacing);
    blocks_ = preparation{*this, fonts}.blocks(document, markdown_ink::normal);
    natural_width_ = 0;
    const arrangement measure{*this};
    for (const auto& value : blocks_)
    {
        natural_width_ = std::max(natural_width_, measure.natural_width(value));
    }
    sections_.clear();
    headings_.clear();
    height_ = 0;
}

void markdown_layout::set_width(float width)
{
    sections_.clear();
    headings_.clear();
    arrangement{*this}.run(width > 0 ? width : unlimited);
}

int markdown_layout::link_at(float x, float y) const
{
    const auto section = std::partition_point(
        sections_.begin(), sections_.end(),
        [&](const markdown_section& value) { return value.bottom <= y; });
    if (section == sections_.end())
    {
        return -1;
    }
    for (const auto& piece : section->texts)
    {
        if (piece.link >= 0 && piece.bounds.contains(x, y))
        {
            return piece.link;
        }
    }
    return -1;
}

std::size_t markdown_layout::byte_at(float x, float y) const
{
    const auto distance = [](float value, float low, float high) {
        return std::max({0.f, low - value, value - high});
    };
    const markdown_section* section = nullptr;
    const markdown_line* line = nullptr;
    std::pair<float, float> nearest;
    const auto consider = [&](const markdown_section& candidate) {
        for (const auto& value : candidate.lines)
        {
            const std::pair place{
                distance(y, value.area.fTop, value.area.fBottom),
                distance(x, value.area.fLeft, value.area.fRight)};
            if (!line || place < nearest)
            {
                section = &candidate;
                line = &value;
                nearest = place;
            }
        }
    };
    // The nearest sections with text on both sides of the point; a rule has
    // none.
    const auto below = std::partition_point(
        sections_.begin(), sections_.end(),
        [&](const markdown_section& value) { return value.bottom <= y; });
    const auto has_text = [](const markdown_section& value) {
        return !value.lines.empty();
    };
    if (const auto next = std::find_if(below, sections_.end(), has_text);
        next != sections_.end())
    {
        consider(*next);
    }
    if (const auto previous = std::find_if(std::make_reverse_iterator(below),
                                           sections_.rend(), has_text);
        previous != sections_.rend())
    {
        consider(*previous);
    }
    if (!line)
    {
        return 0;
    }
    auto result = line->begin;
    float best = std::numeric_limits<float>::infinity();
    for (auto i = line->first_piece; i < line->last_piece; ++i)
    {
        for (const auto& caret : section->texts[i].carets)
        {
            if (std::abs(caret.x - x) < best)
            {
                best = std::abs(caret.x - x);
                result = caret.byte;
            }
        }
    }
    return result;
}

std::vector<SkRect> markdown_layout::selection(const markdown_section& section,
                                               std::size_t begin,
                                               std::size_t end) const
{
    std::vector<SkRect> result;
    if (begin >= end || section.begin > end || section.end < begin)
    {
        return result;
    }
    for (const auto& line : section.lines)
    {
        if (line.begin == line.end)
        {
            // An empty line shows that its line break is selected.
            if (line.begin >= begin && line.begin < end &&
                line.begin < text_.size() && text_[line.begin] == '\n')
            {
                result.push_back(SkRect::MakeXYWH(line.left, line.top, em_ / 3,
                                                  line.bottom - line.top));
            }
            continue;
        }
        const auto first = result.size();
        for (auto i = line.first_piece; i < line.last_piece; ++i)
        {
            const auto& carets = section.texts[i].carets;
            for (std::size_t at = 1; at < carets.size(); ++at)
            {
                if (carets[at - 1].byte < begin || carets[at].byte > end)
                {
                    continue;
                }
                const auto [left, right] =
                    std::minmax(carets[at - 1].x, carets[at].x);
                // Also joins the space around code with the words beside it.
                constexpr float seam = 2 * box_padding + 0.5f;
                if (result.size() > first &&
                    left <= result.back().fRight + seam &&
                    right >= result.back().fLeft - seam)
                {
                    result.back().fLeft = std::min(result.back().fLeft, left);
                    result.back().fRight =
                        std::max(result.back().fRight, right);
                }
                else
                {
                    result.push_back(
                        SkRect::MakeLTRB(left, line.top, right, line.bottom));
                }
            }
        }
    }
    return result;
}

} // namespace circle::detail
