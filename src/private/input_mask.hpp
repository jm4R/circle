#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace circle::detail {

// Parsed QLineEdit/TextInput input mask. Positions are code points of the
// masked text, which always has exactly size() code points: literals at
// separator positions and the blank character in empty input positions.
class input_mask
{
public:
    static std::optional<input_mask> parse(const std::string& mask);

    std::size_t size() const { return positions_.size(); }

    // Fits arbitrary text into the mask like QLineEdit::setText().
    std::string format(const std::string& value) const;

    // Applies replacing code points [start, end) of `masked` by `inserted`
    // with overwrite semantics. Returns the new text and caret, or nothing
    // when an inserted character does not fit.
    std::optional<std::pair<std::string, std::size_t>>
        edit(const std::string& masked, std::size_t start, std::size_t end,
             const std::string& inserted, bool backward) const;

    bool is_acceptable(const std::string& masked) const;
    // The masked text without blanks in input positions, which is what Qt's
    // TextInput.text returns and what validators see.
    std::string strip(const std::string& masked) const;
    // Code point index of the first empty input position, or size().
    std::size_t first_blank(const std::string& masked) const;

private:
    enum class category
    {
        literal,
        letter,
        letter_or_number,
        any,
        digit,
        nonzero_digit,
        digit_or_sign,
        hex,
        binary
    };

    enum class case_mode
    {
        none,
        upper,
        lower
    };

    struct position
    {
        category kind{category::literal};
        bool required{};
        case_mode letter_case{case_mode::none};
        std::uint32_t literal{};
    };

    bool accepts(const position& slot, std::uint32_t value) const;
    std::uint32_t convert_case(const position& slot, std::uint32_t value) const;

    std::vector<position> positions_;
    std::uint32_t blank_{' '};
};

} // namespace circle::detail
