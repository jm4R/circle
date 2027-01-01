#include "private/markdown_document.hpp"

#include "private/display_text.hpp"
#include "private/text_capitalization.hpp"

#include <circle/utils/utf8.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <optional>
#include <utility>

namespace circle::detail {

namespace {

// Containers nested deeper than this become text, which bounds the recursion.
constexpr int maximum_depth = 32;
// Limits of CommonMark, which also bound the time for malformed links.
constexpr int maximum_parentheses = 32;
constexpr std::size_t maximum_label = 999;
constexpr std::size_t none = static_cast<std::size_t>(-1);

struct link_target
{
    std::string url;
};
using link_references = std::map<std::string, link_target>;

bool is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

bool is_digit(char c)
{
    return c >= '0' && c <= '9';
}

bool is_alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool is_punctuation(char c)
{
    return (c >= '!' && c <= '/') || (c >= ':' && c <= '@') ||
           (c >= '[' && c <= '`') || (c >= '{' && c <= '~');
}

std::string_view trim_left(std::string_view value)
{
    while (!value.empty() && is_space(value.front()))
    {
        value.remove_prefix(1);
    }
    return value;
}

std::string_view trim(std::string_view value)
{
    value = trim_left(value);
    while (!value.empty() && is_space(value.back()))
    {
        value.remove_suffix(1);
    }
    return value;
}

std::size_t indent_of(std::string_view line)
{
    const auto first = line.find_first_not_of(' ');
    return first == std::string_view::npos ? line.size() : first;
}

bool is_blank(std::string_view line)
{
    return trim(line).empty();
}

void append_code_point(std::string& out, std::uint32_t value)
{
    if (value == 0 || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
    {
        value = 0xfffd;
    }
    if (value < 0x80)
    {
        out += static_cast<char>(value);
    }
    else if (value < 0x800)
    {
        out += static_cast<char>(0xc0 | value >> 6);
        out += static_cast<char>(0x80 | (value & 0x3f));
    }
    else if (value < 0x10000)
    {
        out += static_cast<char>(0xe0 | value >> 12);
        out += static_cast<char>(0x80 | (value >> 6 & 0x3f));
        out += static_cast<char>(0x80 | (value & 0x3f));
    }
    else
    {
        out += static_cast<char>(0xf0 | value >> 18);
        out += static_cast<char>(0x80 | (value >> 12 & 0x3f));
        out += static_cast<char>(0x80 | (value >> 6 & 0x3f));
        out += static_cast<char>(0x80 | (value & 0x3f));
    }
}

// Appends the character of an entity at the start of text and returns the
// entity's length, or returns 0.
std::size_t append_entity(std::string& out, std::string_view text)
{
    const auto end = text.substr(0, 12).find(';');
    if (text.empty() || text[0] != '&' || end == std::string_view::npos ||
        end < 2)
    {
        return 0;
    }
    const auto name = text.substr(1, end - 1);
    if (name[0] == '#')
    {
        const bool hexadecimal =
            name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
        const auto digits = name.substr(hexadecimal ? 2 : 1);
        if (digits.empty() || digits.size() > (hexadecimal ? 6u : 7u))
        {
            return 0;
        }
        std::uint32_t value = 0;
        for (const char c : digits)
        {
            const auto lower = static_cast<char>(c | 0x20);
            if (is_digit(c))
            {
                value = value * (hexadecimal ? 16 : 10) +
                        static_cast<std::uint32_t>(c - '0');
            }
            else if (hexadecimal && lower >= 'a' && lower <= 'f')
            {
                value =
                    value * 16 + static_cast<std::uint32_t>(lower - 'a' + 10);
            }
            else
            {
                return 0;
            }
        }
        append_code_point(out, value);
        return end + 1;
    }
    static constexpr std::array<std::pair<std::string_view, std::uint32_t>, 22>
        names{{{"amp", '&'},       {"lt", '<'},       {"gt", '>'},
               {"quot", '"'},      {"apos", '\''},    {"nbsp", 0xa0},
               {"copy", 0xa9},     {"reg", 0xae},     {"trade", 0x2122},
               {"hellip", 0x2026}, {"mdash", 0x2014}, {"ndash", 0x2013},
               {"middot", 0xb7},   {"bull", 0x2022},  {"times", 0xd7},
               {"deg", 0xb0},      {"larr", 0x2190},  {"rarr", 0x2192},
               {"uarr", 0x2191},   {"darr", 0x2193},  {"check", 0x2713},
               {"emsp", 0x2003}}};
    const auto found =
        std::find_if(names.begin(), names.end(),
                     [&](const auto& entry) { return entry.first == name; });
    if (found == names.end())
    {
        return 0;
    }
    append_code_point(out, found->second);
    return end + 1;
}

// Resolves backslash escapes and entities, as in link targets.
std::string unescape(std::string_view text)
{
    std::string result;
    for (std::size_t i = 0; i < text.size();)
    {
        if (text[i] == '\\' && i + 1 < text.size() &&
            is_punctuation(text[i + 1]))
        {
            result += text[i + 1];
            i += 2;
        }
        else if (const auto length = append_entity(result, text.substr(i)))
        {
            i += length;
        }
        else
        {
            result += text[i++];
        }
    }
    return result;
}

std::string reference_key(std::string_view label)
{
    std::string result;
    for (const char c : trim(label))
    {
        if (!is_space(c))
        {
            result += c;
        }
        else if (result.back() != ' ')
        {
            result += ' ';
        }
    }
    return capitalize_text(result, font::all_lowercase);
}

// Position after the "]" that closes the label starting after "[" at start.
std::size_t label_end(std::string_view text, std::size_t start)
{
    for (auto i = start + 1; i < text.size(); ++i)
    {
        if (text[i] == '\\')
        {
            ++i;
        }
        else if (text[i] == '[')
        {
            return none;
        }
        else if (text[i] == ']')
        {
            return i + 1;
        }
    }
    return none;
}

std::size_t skip_space(std::string_view text, std::size_t at)
{
    while (at < text.size() && is_space(text[at]))
    {
        ++at;
    }
    return at;
}

// Reads a link target at the position and moves behind it.
std::optional<std::string> read_target(std::string_view text, std::size_t& at)
{
    if (at < text.size() && text[at] == '<')
    {
        for (auto i = at + 1; i < text.size() && text[i] != '\n'; ++i)
        {
            if (text[i] == '\\')
            {
                ++i;
            }
            else if (text[i] == '<')
            {
                return {};
            }
            else if (text[i] == '>')
            {
                auto result = unescape(text.substr(at + 1, i - at - 1));
                at = i + 1;
                return result;
            }
        }
        return {};
    }
    const auto start = at;
    int open = 0;
    for (; at < text.size() && !is_space(text[at]); ++at)
    {
        if (text[at] == '\\' && at + 1 < text.size() &&
            is_punctuation(text[at + 1]))
        {
            ++at;
        }
        else if (text[at] == '(')
        {
            if (++open > maximum_parentheses)
            {
                return {};
            }
        }
        else if (text[at] == ')' && --open < 0)
        {
            break;
        }
    }
    return unescape(text.substr(start, at - start));
}

// Moves behind a title in quotes or parentheses; false if it is not closed.
bool skip_title(std::string_view text, std::size_t& at)
{
    const char open = text[at];
    const char close = open == '(' ? ')' : open;
    for (auto i = at + 1; i < text.size(); ++i)
    {
        if (text[i] == '\\')
        {
            ++i;
        }
        else if (text[i] == close)
        {
            at = i + 1;
            return true;
        }
    }
    return false;
}

bool starts_title(std::string_view text, std::size_t at)
{
    return at < text.size() &&
           (text[at] == '"' || text[at] == '\'' || text[at] == '(');
}

// Takes link definitions off the start of a paragraph.
void take_definitions(std::string& paragraph, link_references& references)
{
    std::string_view text = paragraph;
    while (!text.empty() && text[0] == '[')
    {
        const auto end = label_end(text, 0);
        if (end == none || end >= text.size() || text[end] != ':')
        {
            break;
        }
        const auto key = reference_key(text.substr(1, end - 2));
        auto at = skip_space(text, end + 1);
        if (key.empty() || at == text.size())
        {
            break;
        }
        auto url = read_target(text, at);
        if (!url)
        {
            break;
        }
        const auto line_end = [&](std::size_t from) {
            while (from < text.size() && text[from] == ' ')
            {
                ++from;
            }
            return from == text.size() || text[from] == '\n' ? from : none;
        };
        auto after = line_end(at);
        if (auto title = skip_space(text, at);
            title > at && starts_title(text, title) && skip_title(text, title))
        {
            if (const auto behind = line_end(title); behind != none)
            {
                after = behind;
            }
        }
        if (after == none)
        {
            break;
        }
        references.try_emplace(key, link_target{std::move(*url)});
        text.remove_prefix(std::min(after + 1, text.size()));
    }
    paragraph.erase(0, paragraph.size() - text.size());
}

// ---------------------------------------------------------------------------
// Inline content
// ---------------------------------------------------------------------------

enum class character_class
{
    space,
    punctuation,
    other,
};

character_class classify_before(std::string_view text, std::size_t at)
{
    if (at == 0 || is_space(text[at - 1]))
    {
        return character_class::space;
    }
    if (static_cast<unsigned char>(text[at - 1]) < 0x80)
    {
        return is_punctuation(text[at - 1]) ? character_class::punctuation
                                            : character_class::other;
    }
    // U+2000 to U+206F: typographic spaces, dashes and quotes.
    if (at >= 3 && static_cast<unsigned char>(text[at - 3]) == 0xe2 &&
        (static_cast<unsigned char>(text[at - 2]) == 0x80 ||
         static_cast<unsigned char>(text[at - 2]) == 0x81))
    {
        return character_class::punctuation;
    }
    return character_class::other;
}

character_class classify_after(std::string_view text, std::size_t at)
{
    if (at >= text.size() || is_space(text[at]))
    {
        return character_class::space;
    }
    if (static_cast<unsigned char>(text[at]) < 0x80)
    {
        return is_punctuation(text[at]) ? character_class::punctuation
                                        : character_class::other;
    }
    if (at + 1 < text.size() && static_cast<unsigned char>(text[at]) == 0xe2 &&
        (static_cast<unsigned char>(text[at + 1]) == 0x80 ||
         static_cast<unsigned char>(text[at + 1]) == 0x81))
    {
        return character_class::punctuation;
    }
    return character_class::other;
}

class inline_parser
{
public:
    inline_parser(std::string_view text, const link_references& references)
        : text_{text}, references_{references}
    {
    }

    markdown_inlines parse()
    {
        while (at_ < text_.size())
        {
            step();
        }
        match_emphasis(0);
        return result();
    }

private:
    struct node
    {
        std::string text;
        markdown_style style{markdown_style::none};
        // Index into links_, or -1.
        int link{-1};
    };

    struct delimiter
    {
        std::size_t node;
        char character;
        std::size_t count;
        std::size_t original;
        bool opens;
        bool closes;
        bool used;
    };

    struct bracket
    {
        std::size_t node;
        std::size_t text_start;
        std::size_t delimiters;
        bool image;
        bool active;
    };

    std::string& literal()
    {
        if (nodes_.empty() || sealed_)
        {
            nodes_.emplace_back();
            sealed_ = false;
        }
        return nodes_.back().text;
    }

    std::size_t separate_node(std::string text)
    {
        nodes_.push_back({std::move(text)});
        sealed_ = true;
        return nodes_.size() - 1;
    }

    void step()
    {
        const char c = text_[at_];
        switch (c)
        {
        case '\\':
            escape();
            return;
        case '`':
            code();
            return;
        case '*':
        case '_':
        case '~':
            delimiter_run();
            return;
        case '!':
            if (at_ + 1 < text_.size() && text_[at_ + 1] == '[')
            {
                open_bracket(true);
                return;
            }
            break;
        case '[':
            open_bracket(false);
            return;
        case ']':
            close_bracket();
            return;
        case '<':
            if (angle())
            {
                return;
            }
            break;
        case '&':
            if (const auto length = append_entity(literal(), text_.substr(at_)))
            {
                at_ += length;
                return;
            }
            break;
        case '\n':
            line_end();
            return;
        case 'h':
            if (bare_url())
            {
                return;
            }
            break;
        default:
            break;
        }
        literal() += c;
        ++at_;
    }

    void escape()
    {
        const char next = at_ + 1 < text_.size() ? text_[at_ + 1] : ' ';
        if (next == '\n')
        {
            break_line();
            return;
        }
        if (is_punctuation(next))
        {
            literal() += next;
            at_ += 2;
            return;
        }
        literal() += '\\';
        ++at_;
    }

    void break_line()
    {
        literal() += '\n';
        at_ = skip_space(text_, text_.find('\n', at_) + 1);
    }

    void line_end()
    {
        auto& before = literal();
        const auto kept = before.find_last_not_of(' ') + 1;
        const bool hard = before.size() - kept >= 2;
        before.resize(kept);
        before += hard ? '\n' : ' ';
        at_ = skip_space(text_, at_ + 1);
    }

    std::size_t run_length(std::size_t from) const
    {
        const auto end = text_.find_first_not_of(text_[from], from);
        return (end == std::string_view::npos ? text_.size() : end) - from;
    }

    void code()
    {
        const auto length = run_length(at_);
        const auto start = at_ + length;
        // Every length without a closing run is looked for only once.
        if (length >= closing_missing_.size() || !closing_missing_[length])
        {
            for (auto i = text_.find('`', start); i != std::string_view::npos;)
            {
                const auto found = run_length(i);
                if (found == length)
                {
                    std::string content{text_.substr(start, i - start)};
                    std::replace(content.begin(), content.end(), '\n', ' ');
                    if (content.size() > 2 && content.front() == ' ' &&
                        content.back() == ' ' && !is_blank(content))
                    {
                        content = content.substr(1, content.size() - 2);
                    }
                    nodes_[separate_node(std::move(content))].style =
                        markdown_style::code;
                    at_ = i + length;
                    return;
                }
                i = text_.find('`', i + found);
            }
            if (length < closing_missing_.size())
            {
                closing_missing_[length] = true;
            }
        }
        literal().append(length, '`');
        at_ = start;
    }

    void delimiter_run()
    {
        const char c = text_[at_];
        const auto length = run_length(at_);
        const auto before = classify_before(text_, at_);
        const auto after = classify_after(text_, at_ + length);
        const bool left = after != character_class::space &&
                          (after != character_class::punctuation ||
                           before != character_class::other);
        const bool right = before != character_class::space &&
                           (before != character_class::punctuation ||
                            after != character_class::other);
        bool opens = left;
        bool closes = right;
        if (c == '_')
        {
            opens = left && (!right || before == character_class::punctuation);
            closes = right && (!left || after == character_class::punctuation);
        }
        if (c == '~' && length > 2)
        {
            opens = closes = false;
        }
        const auto node = separate_node(std::string{text_.substr(at_, length)});
        if (opens || closes)
        {
            delimiters_.push_back(
                {node, c, length, length, opens, closes, false});
        }
        at_ += length;
    }

    void open_bracket(bool image)
    {
        const auto length = image ? 2u : 1u;
        const auto node = separate_node(std::string{text_.substr(at_, length)});
        at_ += length;
        brackets_.push_back({node, at_, delimiters_.size(), image, true});
    }

    // Target of the link whose text ends before at_, moving behind it.
    std::optional<std::string> link_behind(const bracket& open)
    {
        auto at = at_ + 1;
        if (at < text_.size() && text_[at] == '(')
        {
            auto inside = skip_space(text_, at + 1);
            if (auto url = read_target(text_, inside))
            {
                auto end = skip_space(text_, inside);
                if (end > inside && starts_title(text_, end) &&
                    skip_title(text_, end))
                {
                    end = skip_space(text_, end);
                }
                if (end < text_.size() && text_[end] == ')')
                {
                    at_ = end + 1;
                    return url;
                }
            }
        }
        auto label = text_.substr(open.text_start, at_ - open.text_start);
        if (at < text_.size() && text_[at] == '[')
        {
            if (const auto end = label_end(text_, at); end != none)
            {
                if (end - at > 2)
                {
                    label = text_.substr(at + 1, end - at - 2);
                }
                at = end;
            }
        }
        if (references_.empty() || label.size() > maximum_label)
        {
            return {};
        }
        const auto found = references_.find(reference_key(label));
        if (found == references_.end())
        {
            return {};
        }
        at_ = at;
        return found->second.url;
    }

    void close_bracket()
    {
        if (!brackets_.empty())
        {
            const auto open = brackets_.back();
            brackets_.pop_back();
            auto url = open.active ? link_behind(open) : std::nullopt;
            if (url)
            {
                match_emphasis(open.delimiters);
                nodes_[open.node].text.clear();
                sealed_ = true;
                if (!open.image)
                {
                    links_.push_back(std::move(*url));
                    for (auto i = open.node; i < nodes_.size(); ++i)
                    {
                        nodes_[i].link = static_cast<int>(links_.size()) - 1;
                    }
                    for (auto& outer : brackets_)
                    {
                        outer.active = outer.active && outer.image;
                    }
                }
                return;
            }
        }
        literal() += ']';
        ++at_;
    }

    void add_link(std::string text, std::string url)
    {
        links_.push_back(std::move(url));
        nodes_[separate_node(std::move(text))].link =
            static_cast<int>(links_.size()) - 1;
    }

    // An address in angle brackets or an HTML tag.
    bool angle()
    {
        const auto rest = text_.substr(at_);
        if (rest.starts_with("<!--"))
        {
            const auto end = rest.find("-->", 4);
            if (end == std::string_view::npos)
            {
                return false;
            }
            at_ += end + 3;
            return true;
        }
        const auto end = rest.find('>');
        if (end == std::string_view::npos || end < 2)
        {
            return false;
        }
        const auto inside = rest.substr(1, end - 1);
        if (inside.find_first_of(" \n<") == std::string_view::npos &&
            is_alpha(inside[0]))
        {
            const auto colon = inside.find(':');
            const bool address =
                colon != std::string_view::npos && colon >= 2 && colon <= 32 &&
                std::all_of(inside.begin(),
                            inside.begin() + static_cast<std::ptrdiff_t>(colon),
                            [](char c) {
                                return is_alpha(c) || is_digit(c) || c == '+' ||
                                       c == '.' || c == '-';
                            });
            const auto at = inside.find('@');
            const bool mail = !address && at != std::string_view::npos &&
                              at + 1 < inside.size();
            if (address || mail)
            {
                add_link(std::string{inside},
                         (mail ? "mailto:" : "") + std::string{inside});
                at_ += end + 1;
                return true;
            }
        }
        const auto length = tag_length(rest);
        if (length == 0)
        {
            return false;
        }
        const auto tag = capitalize_text(
            std::string{rest.substr(1, std::min<std::size_t>(length, 4) - 1)},
            font::all_lowercase);
        if (tag.starts_with("br") && (tag.size() < 3 || !is_alpha(tag[2])))
        {
            literal() += '\n';
            at_ = skip_space(text_, at_ + length);
            return true;
        }
        at_ += length;
        return true;
    }

    static std::size_t tag_length(std::string_view text)
    {
        std::size_t i = 1;
        if (i < text.size() && text[i] == '/')
        {
            ++i;
        }
        if (i >= text.size() || !is_alpha(text[i]))
        {
            return 0;
        }
        while (i < text.size() &&
               (is_alpha(text[i]) || is_digit(text[i]) || text[i] == '-'))
        {
            ++i;
        }
        if (i < text.size() && !is_space(text[i]) && text[i] != '/' &&
            text[i] != '>')
        {
            return 0;
        }
        char quote = 0;
        for (; i < text.size(); ++i)
        {
            if (quote)
            {
                quote = text[i] == quote ? '\0' : quote;
            }
            else if (text[i] == '"' || text[i] == '\'')
            {
                quote = text[i];
            }
            else if (text[i] == '<')
            {
                return 0;
            }
            else if (text[i] == '>')
            {
                return i + 1;
            }
        }
        return 0;
    }

    bool bare_url()
    {
        const auto rest = text_.substr(at_);
        const auto scheme = rest.starts_with("https://")  ? 8u
                            : rest.starts_with("http://") ? 7u
                                                          : 0u;
        if (scheme == 0 ||
            (at_ > 0 && (is_alpha(text_[at_ - 1]) || is_digit(text_[at_ - 1]))))
        {
            return false;
        }
        auto end = std::min(rest.find_first_of(" \n<"), rest.size());
        while (end > scheme)
        {
            const char last = rest[end - 1];
            const auto url = rest.substr(0, end);
            const bool unbalanced =
                last == ')' && std::count(url.begin(), url.end(), ')') >
                                   std::count(url.begin(), url.end(), '(');
            if (!unbalanced && std::string_view{"?!.,:*_~'\"]"}.find(last) ==
                                   std::string_view::npos)
            {
                break;
            }
            --end;
        }
        if (end <= scheme)
        {
            return false;
        }
        const std::string url{rest.substr(0, end)};
        // A link cannot contain another one.
        const bool inside_link =
            std::any_of(brackets_.begin(), brackets_.end(),
                        [](const bracket& value) { return value.active; });
        if (inside_link)
        {
            literal() += url;
        }
        else
        {
            add_link(url, url);
        }
        at_ += end;
        return true;
    }

    // Pairs the delimiters from index bottom on and drops them.
    void match_emphasis(std::size_t bottom)
    {
        // Below these indices no opener was found for a kind of closer.
        std::map<std::array<int, 3>, std::size_t> searched;
        for (auto index = bottom; index < delimiters_.size(); ++index)
        {
            while (delimiters_[index].closes && delimiters_[index].count > 0 &&
                   !delimiters_[index].used)
            {
                auto& closer = delimiters_[index];
                const std::array key{static_cast<int>(closer.character),
                                     static_cast<int>(closer.original % 3),
                                     closer.opens ? 1 : 0};
                const auto limit = searched.contains(key)
                                       ? std::max(bottom, searched[key])
                                       : bottom;
                auto opener = index;
                bool found = false;
                while (opener > limit && !found)
                {
                    --opener;
                    found = pairs(delimiters_[opener], closer);
                }
                if (!found)
                {
                    searched[key] = index;
                    break;
                }
                apply_emphasis(opener, index);
            }
        }
        delimiters_.resize(bottom);
    }

    static bool pairs(const delimiter& opener, const delimiter& closer)
    {
        if (opener.used || !opener.opens || opener.count == 0 ||
            opener.character != closer.character)
        {
            return false;
        }
        if (closer.character == '~')
        {
            return opener.count == closer.count;
        }
        return !((opener.closes || closer.opens) &&
                 (opener.original + closer.original) % 3 == 0 &&
                 (opener.original % 3 != 0 || closer.original % 3 != 0));
    }

    void apply_emphasis(std::size_t opener_index, std::size_t closer_index)
    {
        auto& opener = delimiters_[opener_index];
        auto& closer = delimiters_[closer_index];
        const bool strikeout = closer.character == '~';
        const std::size_t length =
            strikeout ? closer.count
                      : (opener.count >= 2 && closer.count >= 2 ? 2 : 1);
        const auto style = strikeout     ? markdown_style::strikeout
                           : length == 2 ? markdown_style::bold
                                         : markdown_style::italic;
        for (auto i = opener.node + 1; i < closer.node; ++i)
        {
            nodes_[i].style = nodes_[i].style | style;
        }
        for (auto i = opener_index + 1; i < closer_index; ++i)
        {
            delimiters_[i].used = true;
        }
        for (auto* side : {&opener, &closer})
        {
            side->count -= length;
            nodes_[side->node].text.resize(side->count);
        }
    }

    markdown_inlines result()
    {
        markdown_inlines spans;
        for (auto& value : nodes_)
        {
            if (value.text.empty())
            {
                continue;
            }
            std::string link =
                value.link < 0 ? std::string{}
                               : links_[static_cast<std::size_t>(value.link)];
            if (!spans.empty() && spans.back().style == value.style &&
                spans.back().link == link)
            {
                spans.back().text += value.text;
            }
            else
            {
                spans.push_back(
                    {std::move(value.text), value.style, std::move(link)});
            }
        }
        trim_ends(spans);
        return spans;
    }

    // Left-out tags may leave space at both ends.
    static void trim_ends(markdown_inlines& spans)
    {
        const auto plain = [](const markdown_span& value) {
            return !has_style(value.style, markdown_style::code);
        };
        while (!spans.empty() && plain(spans.front()))
        {
            auto& text = spans.front().text;
            text.erase(0, text.size() - trim_left(text).size());
            if (!text.empty())
            {
                break;
            }
            spans.erase(spans.begin());
        }
        while (!spans.empty() && plain(spans.back()))
        {
            auto& text = spans.back().text;
            text.resize(text.find_last_not_of(" \t\n") + 1);
            if (!text.empty())
            {
                break;
            }
            spans.pop_back();
        }
    }

    std::string_view text_;
    const link_references& references_;
    std::size_t at_{};
    std::vector<node> nodes_;
    // The last node is complete, so that text goes to a new one.
    bool sealed_{};
    std::vector<delimiter> delimiters_;
    std::vector<bracket> brackets_;
    std::vector<std::string> links_;
    std::array<bool, 32> closing_missing_{};
};

// ---------------------------------------------------------------------------
// Blocks
// ---------------------------------------------------------------------------

struct source_line
{
    std::string_view text;
    // The same with the tabs that text has spaces for, as code keeps them.
    std::string_view original;
    // Continues a paragraph of a container without its prefix, so it does not
    // start a block.
    bool lazy{};

    // Without the first columns. A tab cut in two stays expanded.
    source_line behind(std::size_t columns) const
    {
        auto result = *this;
        columns = std::min(columns, text.size());
        result.text.remove_prefix(columns);
        const auto tab = original.substr(0, columns).find('\t');
        if (tab == std::string_view::npos)
        {
            result.original.remove_prefix(columns);
        }
        else if (columns % 4 == 0 && tab + 4 >= columns &&
                 tab / 4 == (columns - 1) / 4)
        {
            result.original.remove_prefix(tab + 1);
        }
        else
        {
            result.original = result.text;
        }
        return result;
    }
};
using source_lines = std::vector<source_line>;

struct fence
{
    char character{};
    std::size_t length{};
    std::size_t indent{};
    std::string_view info;
};

std::optional<fence> opening_fence(std::string_view line)
{
    const auto indent = indent_of(line);
    line.remove_prefix(indent);
    if (indent > 3 || line.empty() || (line[0] != '`' && line[0] != '~'))
    {
        return {};
    }
    const auto length = std::min(line.find_first_not_of(line[0]), line.size());
    const auto info = trim(line.substr(length));
    if (length < 3 ||
        (line[0] == '`' && info.find('`') != std::string_view::npos))
    {
        return {};
    }
    return fence{line[0], length, indent, info};
}

bool closes_fence(const fence& open, std::string_view line)
{
    const auto value = opening_fence(line);
    return value && value->character == open.character &&
           value->length >= open.length && value->info.empty();
}

bool is_rule(std::string_view line)
{
    if (indent_of(line) > 3)
    {
        return false;
    }
    line = trim(line);
    if (line.empty() || (line[0] != '-' && line[0] != '*' && line[0] != '_'))
    {
        return false;
    }
    return std::all_of(line.begin(), line.end(),
                       [&](char c) { return c == line[0] || is_space(c); }) &&
           std::count(line.begin(), line.end(), line[0]) >= 3;
}

int heading_level(std::string_view line)
{
    const auto indent = indent_of(line);
    line.remove_prefix(indent);
    const auto level = std::min(line.find_first_not_of('#'), line.size());
    const bool valid = indent <= 3 && level >= 1 && level <= 6 &&
                       (level == line.size() || is_space(line[level]));
    return valid ? static_cast<int>(level) : 0;
}

struct list_marker
{
    char character{};
    bool ordered{};
    int number{};
    std::size_t indent{};
    // Columns before the content of the item.
    std::size_t content{};
    bool empty{};
};

std::optional<list_marker> read_marker(std::string_view line)
{
    list_marker result;
    result.indent = indent_of(line);
    if (result.indent > 3 || result.indent == line.size() || is_rule(line))
    {
        return {};
    }
    auto at = result.indent;
    if (line[at] == '-' || line[at] == '+' || line[at] == '*')
    {
        result.character = line[at];
    }
    else
    {
        const auto digits = at;
        while (at < line.size() && is_digit(line[at]) && at - digits < 9)
        {
            result.number = result.number * 10 + (line[at] - '0');
            ++at;
        }
        if (at == digits || at == line.size() ||
            (line[at] != '.' && line[at] != ')'))
        {
            return {};
        }
        result.ordered = true;
        result.character = line[at];
    }
    ++at;
    const auto rest = line.substr(at);
    if (!rest.empty() && rest[0] != ' ')
    {
        return {};
    }
    const auto spaces = indent_of(rest);
    result.empty = is_blank(rest);
    result.content = at + (result.empty || spaces > 4 ? 1 : spaces);
    return result;
}

bool starts_quote(std::string_view line)
{
    const auto indent = indent_of(line);
    return indent <= 3 && indent < line.size() && line[indent] == '>';
}

std::string_view strip_quote(std::string_view line)
{
    line.remove_prefix(indent_of(line) + 1);
    if (!line.empty() && line[0] == ' ')
    {
        line.remove_prefix(1);
    }
    return line;
}

// Whether the line ends a paragraph before it.
bool interrupts_paragraph(std::string_view line)
{
    if (is_blank(line) || opening_fence(line) || heading_level(line) > 0 ||
        is_rule(line) || starts_quote(line))
    {
        return true;
    }
    const auto marker = read_marker(line);
    return marker && !marker->empty &&
           (!marker->ordered || marker->number == 1);
}

// Follows the lines of a container to tell whether its last line belongs to a
// paragraph, which the next line may continue without the container's prefix.
class open_paragraph
{
public:
    void add(std::string_view line)
    {
        if (fence_)
        {
            while (starts_quote(line))
            {
                line = strip_quote(line);
            }
            if (closes_fence(*fence_, line.substr(std::min(line.size(),
                                                           indent_of(line)))))
            {
                fence_.reset();
            }
            return;
        }
        // Deeper containers are text for the parser, too.
        for (int depth = 0; depth < maximum_depth; ++depth)
        {
            if (starts_quote(line))
            {
                line = strip_quote(line);
                open_ = false;
            }
            else if (const auto marker = read_marker(line);
                     marker && (!open_ || interrupts_paragraph(line)))
            {
                line.remove_prefix(std::min(marker->content, line.size()));
                open_ = false;
            }
            else
            {
                break;
            }
        }
        fence_ = opening_fence(line);
        open_ = !fence_ && !is_blank(line) && heading_level(line) == 0 &&
                !is_rule(line) && (open_ || indent_of(line) < 4);
    }

    bool open() const { return open_; }

private:
    std::optional<fence> fence_;
    bool open_{};
};

std::vector<std::string_view> table_cells(std::string_view line)
{
    line = trim(line);
    if (!line.empty() && line.front() == '|')
    {
        line.remove_prefix(1);
    }
    std::vector<std::string_view> result;
    std::size_t start = 0;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (line[i] == '\\')
        {
            ++i;
        }
        else if (line[i] == '|')
        {
            result.push_back(trim(line.substr(start, i - start)));
            start = i + 1;
        }
    }
    if (start < line.size())
    {
        result.push_back(trim(line.substr(start)));
    }
    return result;
}

std::vector<markdown_alignment> table_alignments(std::string_view line)
{
    if (line.find_first_not_of("|-: ") != std::string_view::npos ||
        line.find('-') == std::string_view::npos ||
        line.find_first_of("|:") == std::string_view::npos)
    {
        return {};
    }
    std::vector<markdown_alignment> result;
    for (auto cell : table_cells(line))
    {
        const bool left = !cell.empty() && cell.front() == ':';
        cell.remove_prefix(left ? 1 : 0);
        const bool right = !cell.empty() && cell.back() == ':';
        cell.remove_suffix(right ? 1 : 0);
        if (cell.empty() ||
            cell.find_first_not_of('-') != std::string_view::npos)
        {
            return {};
        }
        result.push_back(left && right ? markdown_alignment::center
                         : left        ? markdown_alignment::left
                         : right       ? markdown_alignment::right
                                       : markdown_alignment::automatic);
    }
    return result;
}

// A vertical bar in a cell is escaped, also within code.
std::string unescape_bars(std::string_view cell)
{
    std::string result{cell};
    for (auto at = result.find("\\|"); at != std::string::npos;
         at = result.find("\\|", at + 1))
    {
        result.erase(at, 1);
    }
    return result;
}

class block_parser
{
public:
    std::vector<markdown_block> parse(const source_lines& lines)
    {
        bool separated{};
        auto raw = parse_blocks(lines, 0, separated);
        return finish(std::move(raw));
    }

private:
    // Inline content is parsed last, when all link definitions are known.
    struct raw_block
    {
        markdown_block block;
        std::string text;
        std::vector<std::vector<std::string>> rows;
        std::vector<raw_block> children;
    };

    // separated tells whether blank lines lie between the blocks.
    std::vector<raw_block> parse_blocks(const source_lines& lines, int depth,
                                        bool& separated)
    {
        std::vector<raw_block> blocks;
        separated = false;
        const auto count = lines.size();
        for (std::size_t at = 0; at < count;)
        {
            const auto line = lines[at].text;
            if (is_blank(line))
            {
                ++at;
                continue;
            }
            // A list before this block has read the blank lines behind it.
            const bool blank = at > 0 && is_blank(lines[at - 1].text);
            const auto before = blocks.size();
            read_block(lines, at, depth, blocks);
            separated |= blank && before > 0 && blocks.size() > before;
        }
        return blocks;
    }

    void read_block(const source_lines& lines, std::size_t& at, int depth,
                    std::vector<raw_block>& blocks)
    {
        const auto line = lines[at].text;
        if (lines[at].lazy)
        {
            read_paragraph(lines, at, blocks);
        }
        else if (indent_of(line) >= 4)
        {
            read_indented_code(lines, at, blocks);
        }
        else if (const auto open = opening_fence(line))
        {
            read_fenced_code(lines, at, *open, blocks);
        }
        else if (const int level = heading_level(line))
        {
            add_heading(line, level, blocks);
            ++at;
        }
        else if (is_rule(line))
        {
            blocks.emplace_back().block.type = markdown_block_type::rule;
            ++at;
        }
        else if (starts_quote(line) && depth < maximum_depth)
        {
            read_quote(lines, at, depth, blocks);
        }
        else if (const auto marker = read_marker(line);
                 marker && depth < maximum_depth)
        {
            read_list(lines, at, depth, *marker, blocks);
        }
        else if (trim_left(line).starts_with("<!--"))
        {
            skip_comment(lines, at);
        }
        else if (!read_table(lines, at, blocks))
        {
            read_paragraph(lines, at, blocks);
        }
    }

    static void read_indented_code(const source_lines& lines, std::size_t& at,
                                   std::vector<raw_block>& blocks)
    {
        auto& code = blocks.emplace_back().block;
        code.type = markdown_block_type::code;
        std::size_t end = at;
        for (auto i = at; i < lines.size() && !lines[i].lazy; ++i)
        {
            if (is_blank(lines[i].text))
            {
                continue;
            }
            if (indent_of(lines[i].text) < 4)
            {
                break;
            }
            end = i + 1;
        }
        for (; at < end; ++at)
        {
            code.code += lines[at].behind(4).original;
            code.code += at + 1 < end ? "\n" : "";
        }
    }

    static void read_fenced_code(const source_lines& lines, std::size_t& at,
                                 const fence& open,
                                 std::vector<raw_block>& blocks)
    {
        auto& code = blocks.emplace_back().block;
        code.type = markdown_block_type::code;
        code.language =
            unescape(open.info.substr(0, open.info.find_first_of(" \t")));
        bool first = true;
        for (++at; at < lines.size(); ++at)
        {
            const auto text = lines[at].text;
            if (closes_fence(open, text))
            {
                ++at;
                break;
            }
            code.code += first ? "" : "\n";
            code.code += lines[at]
                             .behind(std::min(indent_of(text), open.indent))
                             .original;
            first = false;
        }
    }

    static void add_heading(std::string_view line, int level,
                            std::vector<raw_block>& blocks)
    {
        auto& heading = blocks.emplace_back();
        heading.block.type = markdown_block_type::heading;
        heading.block.level = level;
        auto text =
            trim(trim_left(line).substr(static_cast<std::size_t>(level)));
        const auto end = text.find_last_not_of('#');
        if (end == std::string_view::npos)
        {
            text = {};
        }
        else if (end + 1 < text.size() && is_space(text[end]))
        {
            text = trim(text.substr(0, end));
        }
        heading.text = text;
    }

    void read_quote(const source_lines& lines, std::size_t& at, int depth,
                    std::vector<raw_block>& blocks)
    {
        source_lines inner;
        open_paragraph paragraph;
        for (; at < lines.size(); ++at)
        {
            const auto text = lines[at].text;
            if (!lines[at].lazy && starts_quote(text))
            {
                inner.push_back(
                    lines[at].behind(text.size() - strip_quote(text).size()));
                paragraph.add(inner.back().text);
            }
            else if (paragraph.open() &&
                     (lines[at].lazy ||
                      (!interrupts_paragraph(text) && !read_marker(text))))
            {
                inner.push_back({text, text, true});
            }
            else
            {
                break;
            }
        }
        bool separated{};
        raw_block quote;
        quote.block.type = markdown_block_type::quote;
        quote.children = parse_blocks(inner, depth + 1, separated);
        blocks.push_back(std::move(quote));
    }

    void read_list(const source_lines& lines, std::size_t& at, int depth,
                   const list_marker& first, std::vector<raw_block>& blocks)
    {
        raw_block list;
        list.block.type = markdown_block_type::list;
        list.block.ordered = first.ordered;
        list.block.start = first.number;
        bool blank_before = false;
        while (at < lines.size() && !lines[at].lazy)
        {
            if (is_blank(lines[at].text))
            {
                blank_before = true;
                ++at;
                continue;
            }
            const auto marker = read_marker(lines[at].text);
            if (!marker || marker->character != first.character ||
                marker->ordered != first.ordered)
            {
                break;
            }
            if (blank_before)
            {
                list.block.tight = false;
                blank_before = false;
            }
            read_item(lines, at, depth, *marker, list, blank_before);
        }
        blocks.push_back(std::move(list));
    }

    void read_item(const source_lines& lines, std::size_t& at, int depth,
                   const list_marker& marker, raw_block& list,
                   bool& blank_after)
    {
        source_lines inner;
        open_paragraph paragraph;
        const auto add = [&](const source_line& line) {
            inner.push_back(line);
            paragraph.add(line.text);
        };
        add(lines[at].behind(marker.content));
        for (++at; at < lines.size(); ++at)
        {
            const auto text = lines[at].text;
            if (is_blank(text))
            {
                // An item that starts with a blank line ends at the next one.
                if (marker.empty && inner.size() == 1)
                {
                    break;
                }
                add({});
            }
            else if (!lines[at].lazy && indent_of(text) >= marker.content)
            {
                add(lines[at].behind(marker.content));
            }
            else if (paragraph.open() &&
                     (lines[at].lazy ||
                      (!interrupts_paragraph(text) && !read_marker(text))))
            {
                inner.push_back({text, text, true});
            }
            else
            {
                break;
            }
        }
        blank_after =
            !inner.empty() && inner.size() > 1 && is_blank(inner.back().text);

        raw_block item;
        item.block.type = markdown_block_type::list_item;
        auto& start = inner.front().text;
        if (const auto text = trim_left(start);
            text.size() > 3 && text[0] == '[' && text[2] == ']' &&
            text[3] == ' ' && (text[1] == ' ' || (text[1] | 0x20) == 'x'))
        {
            item.block.task = true;
            item.block.checked = text[1] != ' ';
            start = trim_left(text.substr(3));
        }
        bool separated{};
        item.children = parse_blocks(inner, depth + 1, separated);
        list.block.tight = list.block.tight && !separated;
        list.children.push_back(std::move(item));
    }

    static void skip_comment(const source_lines& lines, std::size_t& at)
    {
        while (at < lines.size())
        {
            if (lines[at++].text.find("-->") != std::string_view::npos)
            {
                return;
            }
        }
    }

    static bool starts_table(const source_lines& lines, std::size_t at)
    {
        if (at + 1 >= lines.size() || lines[at].lazy || lines[at + 1].lazy ||
            lines[at].text.find('|') == std::string_view::npos)
        {
            return false;
        }
        const auto alignments = table_alignments(lines[at + 1].text);
        return !alignments.empty() &&
               table_cells(lines[at].text).size() == alignments.size();
    }

    static bool read_table(const source_lines& lines, std::size_t& at,
                           std::vector<raw_block>& blocks)
    {
        if (!starts_table(lines, at))
        {
            return false;
        }
        auto& table = blocks.emplace_back();
        table.block.type = markdown_block_type::table;
        table.block.alignments = table_alignments(lines[at + 1].text);
        const auto add_row = [&](std::string_view line) {
            auto& row = table.rows.emplace_back();
            for (const auto cell : table_cells(line))
            {
                row.push_back(unescape_bars(cell));
            }
            row.resize(table.block.alignments.size());
        };
        add_row(lines[at].text);
        for (at += 2; at < lines.size() && !lines[at].lazy &&
                      !interrupts_paragraph(lines[at].text);
             ++at)
        {
            add_row(lines[at].text);
        }
        return true;
    }

    void read_paragraph(const source_lines& lines, std::size_t& at,
                        std::vector<raw_block>& blocks)
    {
        std::string text{trim_left(lines[at].text)};
        int level = 0;
        for (++at; at < lines.size(); ++at)
        {
            const auto line = lines[at].text;
            if (!lines[at].lazy)
            {
                const auto underline = trim(line);
                if (indent_of(line) <= 3 && !underline.empty() &&
                    (underline[0] == '=' || underline[0] == '-') &&
                    underline.find_first_not_of(underline[0]) ==
                        std::string_view::npos)
                {
                    level = underline[0] == '=' ? 1 : 2;
                    ++at;
                    break;
                }
                if (interrupts_paragraph(line) || starts_table(lines, at))
                {
                    break;
                }
            }
            text += '\n';
            text += trim_left(line);
        }
        take_definitions(text, references_);
        if (is_blank(text))
        {
            return;
        }
        auto& paragraph = blocks.emplace_back();
        paragraph.block.type = level > 0 ? markdown_block_type::heading
                                         : markdown_block_type::paragraph;
        paragraph.block.level = level;
        paragraph.text = trim(text);
    }

    std::vector<markdown_block> finish(std::vector<raw_block> raw) const
    {
        std::vector<markdown_block> result;
        for (auto& value : raw)
        {
            auto& block = value.block;
            block.content = inline_parser{value.text, references_}.parse();
            // Only tags and comments.
            if (block.type == markdown_block_type::paragraph &&
                block.content.empty())
            {
                continue;
            }
            for (const auto& row : value.rows)
            {
                auto& cells = block.rows.emplace_back();
                for (const auto& cell : row)
                {
                    cells.push_back(inline_parser{cell, references_}.parse());
                }
            }
            block.children = finish(std::move(value.children));
            result.push_back(std::move(block));
        }
        return result;
    }

    link_references references_;
};

// Replaces the tabs that indent a line or its content, where they stand for the
// spaces up to the next multiple of four columns.
std::string expand_indent(std::string_view line)
{
    const auto end = line.find_first_not_of(" \t>-+*.)0123456789");
    const auto prefix = line.substr(0, end);
    if (prefix.find('\t') == std::string_view::npos)
    {
        return std::string{line};
    }
    std::string result;
    for (const char c : prefix)
    {
        if (c == '\t')
        {
            result.append(4 - result.size() % 4, ' ');
        }
        else
        {
            result += c;
        }
    }
    result += line.substr(prefix.size());
    return result;
}

} // namespace

std::vector<markdown_block> parse_markdown(std::string_view input)
{
    const auto valid = display_text(std::string{input});
    std::string_view source = valid;
    std::vector<std::string> expanded;
    std::vector<std::string_view> originals;
    while (!source.empty())
    {
        const auto end = std::min(source.find_first_of("\r\n"), source.size());
        originals.push_back(source.substr(0, end));
        expanded.push_back(expand_indent(originals.back()));
        source.remove_prefix(end);
        if (source.starts_with("\r\n"))
        {
            source.remove_prefix(1);
        }
        source.remove_prefix(source.empty() ? 0 : 1);
    }
    source_lines lines;
    lines.reserve(expanded.size());
    for (std::size_t i = 0; i < expanded.size(); ++i)
    {
        lines.push_back({expanded[i], originals[i]});
    }
    return block_parser{}.parse(lines);
}

std::string plain_text(const markdown_inlines& content)
{
    std::string result;
    for (const auto& span : content)
    {
        result += span.text;
    }
    return result;
}

std::string markdown_anchor(std::string_view heading)
{
    std::string result;
    for (const char c :
         capitalize_text(std::string{heading}, font::all_lowercase))
    {
        if (c == ' ')
        {
            result += '-';
        }
        else if (!is_punctuation(c) || c == '-' || c == '_')
        {
            result += c;
        }
    }
    return result;
}

} // namespace circle::detail
