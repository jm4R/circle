#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace circle::detail {

// A small Thompson-NFA regular expression matcher over code points that can
// report whether an input is a complete match or a prefix of one, which
// std::regex cannot. It supports literals, '.', classes with ranges and
// negation, \d \D \w \W \s \S and escaped metacharacters, groups and
// non-capturing groups, alternation, * + ? and {n}, {n,}, {n,m}. The whole
// input must match, so ^ and $ are accepted only at the pattern's ends.
// Backreferences, lookaround and lazy/possessive semantics are not supported.
class partial_regex
{
public:
    enum class result
    {
        no_match,
        partial,
        full
    };

    static std::optional<partial_regex> compile(const std::string& pattern);

    result match(const std::string& utf8_input) const;

private:
    struct code_range
    {
        std::uint32_t first;
        std::uint32_t last;
    };

    struct state
    {
        enum kind_t
        {
            consume,
            split,
            accept
        } kind{accept};
        std::vector<code_range> ranges;
        bool negated{};
        int next{-1};
        int alternative{-1};
    };

    struct program
    {
        std::vector<state> states;
        int start{};
    };

    friend class partial_regex_compiler;
    std::shared_ptr<const program> program_;
};

} // namespace circle::detail
