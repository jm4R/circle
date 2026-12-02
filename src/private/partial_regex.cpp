#include "private/partial_regex.hpp"

#include <circle/utils/utf8.hpp>

#include <cstddef>
#include <limits>
#include <utility>

namespace circle::detail {

namespace {

constexpr std::uint32_t max_code_point = 0x10ffff;
constexpr int unbounded = -1;
constexpr std::size_t max_states = 100000;
constexpr int max_repeat = 1000;

struct node
{
    enum kind_t
    {
        empty,
        characters,
        sequence,
        alternation,
        repeat
    } kind{empty};
    std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
    bool negated{};
    std::vector<node> children;
    int minimum{};
    int maximum{};
};

using ranges_t = std::vector<std::pair<std::uint32_t, std::uint32_t>>;

void append_class(char name, ranges_t& ranges, bool& negated)
{
    switch (name)
    {
    case 'D':
        negated = true;
        [[fallthrough]];
    case 'd':
        ranges.push_back({'0', '9'});
        return;
    case 'W':
        negated = true;
        [[fallthrough]];
    case 'w':
        ranges.push_back({'0', '9'});
        ranges.push_back({'A', 'Z'});
        ranges.push_back({'a', 'z'});
        ranges.push_back({'_', '_'});
        return;
    case 'S':
        negated = true;
        [[fallthrough]];
    case 's':
        ranges.push_back({'\t', '\r'});
        ranges.push_back({' ', ' '});
        return;
    default:
        return;
    }
}

bool is_class_escape(char value)
{
    switch (value)
    {
    case 'd':
    case 'D':
    case 'w':
    case 'W':
    case 's':
    case 'S':
        return true;
    default:
        return false;
    }
}

bool is_alnum(std::uint32_t value)
{
    return (value >= '0' && value <= '9') || (value >= 'a' && value <= 'z') ||
           (value >= 'A' && value <= 'Z');
}

class parser
{
public:
    explicit parser(std::vector<std::uint32_t> pattern)
        : pattern_{std::move(pattern)}
    {
    }

    std::optional<node> parse()
    {
        auto result = parse_alternation();
        if (!result || position_ != pattern_.size())
        {
            return std::nullopt;
        }
        return result;
    }

private:
    bool at_end() const { return position_ >= pattern_.size(); }
    std::uint32_t peek() const { return pattern_[position_]; }

    std::optional<node> parse_alternation()
    {
        node result;
        result.kind = node::alternation;
        auto first = parse_sequence();
        if (!first)
        {
            return std::nullopt;
        }
        result.children.push_back(std::move(*first));
        while (!at_end() && peek() == '|')
        {
            ++position_;
            auto next = parse_sequence();
            if (!next)
            {
                return std::nullopt;
            }
            result.children.push_back(std::move(*next));
        }
        if (result.children.size() == 1)
        {
            return std::move(result.children.front());
        }
        return result;
    }

    std::optional<node> parse_sequence()
    {
        node result;
        result.kind = node::sequence;
        while (!at_end() && peek() != '|' && peek() != ')')
        {
            auto atom = parse_atom();
            if (!atom)
            {
                return std::nullopt;
            }
            auto quantified = parse_quantifiers(std::move(*atom));
            if (!quantified)
            {
                return std::nullopt;
            }
            result.children.push_back(std::move(*quantified));
        }
        return result;
    }

    std::optional<int> parse_number()
    {
        if (at_end() || peek() < '0' || peek() > '9')
        {
            return std::nullopt;
        }
        int value = 0;
        while (!at_end() && peek() >= '0' && peek() <= '9')
        {
            value = value * 10 + static_cast<int>(peek() - '0');
            if (value > max_repeat)
            {
                return std::nullopt;
            }
            ++position_;
        }
        return value;
    }

    std::optional<std::pair<int, int>> parse_braces()
    {
        const auto saved = position_;
        ++position_;
        const auto minimum = parse_number();
        if (!minimum)
        {
            position_ = saved;
            return std::nullopt;
        }
        int maximum = *minimum;
        if (!at_end() && peek() == ',')
        {
            ++position_;
            if (!at_end() && peek() == '}')
            {
                maximum = unbounded;
            }
            else
            {
                const auto parsed = parse_number();
                if (!parsed)
                {
                    position_ = saved;
                    return std::nullopt;
                }
                maximum = *parsed;
            }
        }
        if (at_end() || peek() != '}')
        {
            position_ = saved;
            return std::nullopt;
        }
        ++position_;
        return std::pair{*minimum, maximum};
    }

    std::optional<node> parse_quantifiers(node atom)
    {
        while (!at_end())
        {
            int minimum = 0;
            int maximum = 0;
            const auto symbol = peek();
            if (symbol == '*')
            {
                maximum = unbounded;
                ++position_;
            }
            else if (symbol == '+')
            {
                minimum = 1;
                maximum = unbounded;
                ++position_;
            }
            else if (symbol == '?')
            {
                maximum = 1;
                ++position_;
            }
            else if (symbol == '{')
            {
                const auto bounds = parse_braces();
                if (!bounds)
                {
                    return atom;
                }
                std::tie(minimum, maximum) = *bounds;
                if (maximum != unbounded && maximum < minimum)
                {
                    return std::nullopt;
                }
            }
            else
            {
                return atom;
            }
            if (!at_end() && peek() == '?')
            {
                ++position_;
            }
            else if (!at_end() && peek() == '+')
            {
                return std::nullopt;
            }
            node repeated;
            repeated.kind = node::repeat;
            repeated.minimum = minimum;
            repeated.maximum = maximum;
            repeated.children.push_back(std::move(atom));
            atom = std::move(repeated);
        }
        return atom;
    }

    std::optional<std::uint32_t> parse_hex(std::size_t digits)
    {
        std::uint32_t value = 0;
        for (std::size_t i = 0; i < digits; ++i)
        {
            if (at_end())
            {
                return std::nullopt;
            }
            const auto c = peek();
            std::uint32_t digit;
            if (c >= '0' && c <= '9')
            {
                digit = c - '0';
            }
            else if (c >= 'a' && c <= 'f')
            {
                digit = c - 'a' + 10;
            }
            else if (c >= 'A' && c <= 'F')
            {
                digit = c - 'A' + 10;
            }
            else
            {
                return std::nullopt;
            }
            value = value * 16 + digit;
            ++position_;
        }
        return value;
    }

    // Parses the escape after '\'; returns false for unsupported escapes.
    bool parse_escape(ranges_t& ranges, bool& negated, bool in_class)
    {
        if (at_end())
        {
            return false;
        }
        const auto escaped = peek();
        ++position_;
        if (escaped < 0x80 && is_class_escape(static_cast<char>(escaped)))
        {
            if (in_class &&
                (escaped == 'D' || escaped == 'W' || escaped == 'S'))
            {
                return false;
            }
            append_class(static_cast<char>(escaped), ranges, negated);
            return true;
        }
        std::uint32_t literal = escaped;
        switch (escaped)
        {
        case 'n':
            literal = '\n';
            break;
        case 't':
            literal = '\t';
            break;
        case 'r':
            literal = '\r';
            break;
        case 'f':
            literal = '\f';
            break;
        case 'v':
            literal = '\v';
            break;
        case 'x':
        {
            const auto value = parse_hex(2);
            if (!value)
            {
                return false;
            }
            literal = *value;
            break;
        }
        case 'u':
        {
            const auto value = parse_hex(4);
            if (!value)
            {
                return false;
            }
            literal = *value;
            break;
        }
        default:
            if (is_alnum(escaped))
            {
                return false;
            }
        }
        ranges.push_back({literal, literal});
        return true;
    }

    std::optional<node> parse_class()
    {
        node result;
        result.kind = node::characters;
        if (!at_end() && peek() == '^')
        {
            result.negated = true;
            ++position_;
        }
        bool first = true;
        while (!at_end() && (peek() != ']' || first))
        {
            first = false;
            std::uint32_t low;
            if (peek() == '\\')
            {
                ++position_;
                ranges_t escaped;
                bool escaped_negated = false;
                if (!parse_escape(escaped, escaped_negated, true))
                {
                    return std::nullopt;
                }
                if (escaped.size() != 1 ||
                    escaped[0].first != escaped[0].second)
                {
                    result.ranges.insert(result.ranges.end(), escaped.begin(),
                                         escaped.end());
                    continue;
                }
                low = escaped[0].first;
            }
            else
            {
                low = peek();
                ++position_;
            }
            std::uint32_t high = low;
            if (position_ + 1 < pattern_.size() && peek() == '-' &&
                pattern_[position_ + 1] != ']')
            {
                ++position_;
                if (peek() == '\\')
                {
                    ++position_;
                    ranges_t escaped;
                    bool escaped_negated = false;
                    if (!parse_escape(escaped, escaped_negated, true) ||
                        escaped.size() != 1 ||
                        escaped[0].first != escaped[0].second)
                    {
                        return std::nullopt;
                    }
                    high = escaped[0].first;
                }
                else
                {
                    high = peek();
                    ++position_;
                }
                if (high < low)
                {
                    return std::nullopt;
                }
            }
            result.ranges.push_back({low, high});
        }
        if (at_end())
        {
            return std::nullopt;
        }
        ++position_;
        return result;
    }

    std::optional<node> parse_atom()
    {
        const auto symbol = peek();
        ++position_;
        node result;
        result.kind = node::characters;
        switch (symbol)
        {
        case '(':
        {
            if (position_ + 1 < pattern_.size() && peek() == '?')
            {
                if (pattern_[position_ + 1] != ':')
                {
                    return std::nullopt;
                }
                position_ += 2;
            }
            auto inner = parse_alternation();
            if (!inner || at_end() || peek() != ')')
            {
                return std::nullopt;
            }
            ++position_;
            return inner;
        }
        case '[':
            return parse_class();
        case '.':
            result.negated = true;
            result.ranges.push_back({'\n', '\n'});
            return result;
        case '\\':
            if (!parse_escape(result.ranges, result.negated, false))
            {
                return std::nullopt;
            }
            return result;
        case '*':
        case '+':
        case '?':
        case ')':
        case '^':
        case '$':
            return std::nullopt;
        default:
            result.ranges.push_back({symbol, symbol});
            return result;
        }
    }

    std::vector<std::uint32_t> pattern_;
    std::size_t position_{};
};

std::vector<std::uint32_t> decode(const std::string& value)
{
    std::vector<std::uint32_t> result;
    for (std::size_t offset = 0; offset < value.size();
         offset = utf8::next_codepoint(value, offset))
    {
        result.push_back(utf8::decode_codepoint(value, offset));
    }
    return result;
}

} // namespace

class partial_regex_compiler
{
public:
    using state = partial_regex::state;

    bool compile(const node& value, partial_regex::program& output)
    {
        program_ = &output;
        const int accept = add(state{});
        const auto start = emit(value, accept);
        if (!start)
        {
            return false;
        }
        output.start = *start;
        return true;
    }

private:
    int add(state value)
    {
        program_->states.push_back(std::move(value));
        return static_cast<int>(program_->states.size()) - 1;
    }

    int add_split(int first, int second)
    {
        state value;
        value.kind = state::split;
        value.next = first;
        value.alternative = second;
        return add(std::move(value));
    }

    std::optional<int> emit(const node& value, int next)
    {
        if (program_->states.size() > max_states)
        {
            return std::nullopt;
        }
        switch (value.kind)
        {
        case node::empty:
            return next;
        case node::characters:
        {
            state consume;
            consume.kind = state::consume;
            consume.negated = value.negated;
            for (const auto& [first, last] : value.ranges)
            {
                consume.ranges.push_back({first, last});
            }
            consume.next = next;
            return add(std::move(consume));
        }
        case node::sequence:
        {
            int current = next;
            for (auto it = value.children.rbegin(); it != value.children.rend();
                 ++it)
            {
                const auto start = emit(*it, current);
                if (!start)
                {
                    return std::nullopt;
                }
                current = *start;
            }
            return current;
        }
        case node::alternation:
        {
            std::optional<int> current;
            for (auto it = value.children.rbegin(); it != value.children.rend();
                 ++it)
            {
                const auto start = emit(*it, next);
                if (!start)
                {
                    return std::nullopt;
                }
                current = current ? add_split(*start, *current) : *start;
            }
            return current ? *current : next;
        }
        case node::repeat:
        {
            const auto& body = value.children.front();
            int current = next;
            if (value.maximum == unbounded)
            {
                const int loop = add_split(-1, next);
                const auto start = emit(body, loop);
                if (!start)
                {
                    return std::nullopt;
                }
                program_->states[static_cast<std::size_t>(loop)].next = *start;
                current = loop;
            }
            else
            {
                for (int i = value.minimum; i < value.maximum; ++i)
                {
                    const auto start = emit(body, current);
                    if (!start)
                    {
                        return std::nullopt;
                    }
                    current = add_split(*start, next);
                }
            }
            for (int i = 0; i < value.minimum; ++i)
            {
                const auto start = emit(body, current);
                if (!start)
                {
                    return std::nullopt;
                }
                current = *start;
            }
            return current;
        }
        }
        return std::nullopt;
    }

    partial_regex::program* program_{};
};

std::optional<partial_regex> partial_regex::compile(const std::string& pattern)
{
    auto code_points = decode(pattern);
    if (!code_points.empty() && code_points.front() == '^')
    {
        code_points.erase(code_points.begin());
    }
    if (!code_points.empty() && code_points.back() == '$')
    {
        std::size_t backslashes = 0;
        for (auto it = code_points.rbegin() + 1;
             it != code_points.rend() && *it == '\\'; ++it)
        {
            ++backslashes;
        }
        if (backslashes % 2 == 0)
        {
            code_points.pop_back();
        }
    }
    auto tree = parser{std::move(code_points)}.parse();
    if (!tree)
    {
        return std::nullopt;
    }
    auto compiled = std::make_shared<program>();
    if (!partial_regex_compiler{}.compile(*tree, *compiled))
    {
        return std::nullopt;
    }
    partial_regex result;
    result.program_ = std::move(compiled);
    return result;
}

partial_regex::result partial_regex::match(const std::string& utf8_input) const
{
    const auto& states = program_->states;
    std::vector<int> current;
    std::vector<int> next;
    std::vector<std::size_t> visited(states.size(), 0);
    std::size_t generation = 0;

    const auto add_state = [&](std::vector<int>& set, int index) {
        std::vector<int> pending{index};
        while (!pending.empty())
        {
            const int candidate = pending.back();
            pending.pop_back();
            auto& mark = visited[static_cast<std::size_t>(candidate)];
            if (mark == generation)
            {
                continue;
            }
            mark = generation;
            const auto& value = states[static_cast<std::size_t>(candidate)];
            if (value.kind == state::split)
            {
                pending.push_back(value.alternative);
                pending.push_back(value.next);
            }
            else
            {
                set.push_back(candidate);
            }
        }
    };

    ++generation;
    add_state(current, program_->start);
    for (const auto code_point : decode(utf8_input))
    {
        ++generation;
        next.clear();
        for (const int index : current)
        {
            const auto& value = states[static_cast<std::size_t>(index)];
            if (value.kind != state::consume)
            {
                continue;
            }
            bool inside = false;
            for (const auto& range : value.ranges)
            {
                if (code_point >= range.first && code_point <= range.last)
                {
                    inside = true;
                    break;
                }
            }
            if (inside != value.negated && code_point <= max_code_point)
            {
                add_state(next, value.next);
            }
        }
        std::swap(current, next);
        if (current.empty())
        {
            return result::no_match;
        }
    }
    bool can_continue = false;
    for (const int index : current)
    {
        const auto kind = states[static_cast<std::size_t>(index)].kind;
        if (kind == state::accept)
        {
            return result::full;
        }
        can_continue = can_continue || kind == state::consume;
    }
    return can_continue ? result::partial : result::no_match;
}

} // namespace circle::detail
