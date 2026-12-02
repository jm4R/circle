#include "private/input_mask.hpp"

#include <circle/utils/utf8.hpp>

#include <algorithm>

namespace circle::detail {

namespace {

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

void append_utf8(std::string& output, std::uint32_t value)
{
    if (value < 0x80)
    {
        output.push_back(static_cast<char>(value));
    }
    else if (value < 0x800)
    {
        output.push_back(static_cast<char>(0xc0 | (value >> 6)));
        output.push_back(static_cast<char>(0x80 | (value & 0x3f)));
    }
    else if (value < 0x10000)
    {
        output.push_back(static_cast<char>(0xe0 | (value >> 12)));
        output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (value & 0x3f)));
    }
    else
    {
        output.push_back(static_cast<char>(0xf0 | (value >> 18)));
        output.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (value & 0x3f)));
    }
}

std::string encode(const std::vector<std::uint32_t>& value)
{
    std::string result;
    for (const auto code_point : value)
    {
        append_utf8(result, code_point);
    }
    return result;
}

bool is_ascii_digit(std::uint32_t value)
{
    return value >= '0' && value <= '9';
}

bool is_letter(std::uint32_t value)
{
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
           (value >= 0xc0 && utf8::is_word_codepoint(value));
}

} // namespace

std::optional<input_mask> input_mask::parse(const std::string& mask)
{
    if (mask.empty())
    {
        return std::nullopt;
    }
    input_mask result;
    auto code_points = decode(mask);
    for (std::size_t i = 0; i < code_points.size(); ++i)
    {
        if (code_points[i] == ';')
        {
            if (i + 1 < code_points.size())
            {
                result.blank_ = code_points[i + 1];
            }
            code_points.resize(i);
            break;
        }
    }

    auto letter_case = case_mode::none;
    bool escaped = false;
    for (const auto symbol : code_points)
    {
        position slot;
        slot.letter_case = letter_case;
        if (escaped)
        {
            escaped = false;
            slot.literal = symbol;
            result.positions_.push_back(slot);
            continue;
        }
        switch (symbol)
        {
        case '\\':
            escaped = true;
            continue;
        case '>':
            letter_case = case_mode::upper;
            continue;
        case '<':
            letter_case = case_mode::lower;
            continue;
        case '!':
            letter_case = case_mode::none;
            continue;
        case '[':
        case ']':
        case '{':
        case '}':
            continue;
        case 'A':
        case 'a':
            slot.kind = category::letter;
            break;
        case 'N':
        case 'n':
            slot.kind = category::letter_or_number;
            break;
        case 'X':
        case 'x':
            slot.kind = category::any;
            break;
        case '9':
        case '0':
            slot.kind = category::digit;
            break;
        case 'D':
        case 'd':
            slot.kind = category::nonzero_digit;
            break;
        case '#':
            slot.kind = category::digit_or_sign;
            break;
        case 'H':
        case 'h':
            slot.kind = category::hex;
            break;
        case 'B':
        case 'b':
            slot.kind = category::binary;
            break;
        default:
            slot.literal = symbol;
            break;
        }
        if (slot.kind != category::literal)
        {
            slot.required = symbol == 'A' || symbol == 'N' || symbol == 'X' ||
                            symbol == '9' || symbol == 'D' || symbol == 'H' ||
                            symbol == 'B';
        }
        result.positions_.push_back(slot);
    }
    if (result.positions_.empty())
    {
        return std::nullopt;
    }
    return result;
}

bool input_mask::accepts(const position& slot, std::uint32_t value) const
{
    switch (slot.kind)
    {
    case category::literal:
        return value == slot.literal;
    case category::letter:
        return is_letter(value);
    case category::letter_or_number:
        return is_letter(value) || is_ascii_digit(value);
    case category::any:
        return value != blank_ && value >= ' ';
    case category::digit:
        return is_ascii_digit(value);
    case category::nonzero_digit:
        return value >= '1' && value <= '9';
    case category::digit_or_sign:
        return is_ascii_digit(value) || value == '+' || value == '-';
    case category::hex:
        return is_ascii_digit(value) || (value >= 'a' && value <= 'f') ||
               (value >= 'A' && value <= 'F');
    case category::binary:
        return value == '0' || value == '1';
    }
    return false;
}

std::uint32_t input_mask::convert_case(const position& slot,
                                       std::uint32_t value) const
{
    if (slot.letter_case == case_mode::upper && value >= 'a' && value <= 'z')
    {
        return value - 'a' + 'A';
    }
    if (slot.letter_case == case_mode::lower && value >= 'A' && value <= 'Z')
    {
        return value - 'A' + 'a';
    }
    return value;
}

std::string input_mask::format(const std::string& value) const
{
    const auto input = decode(value);
    std::vector<std::uint32_t> result;
    result.reserve(positions_.size());
    std::size_t next = 0;
    for (const auto& slot : positions_)
    {
        if (slot.kind == category::literal)
        {
            if (next < input.size() && input[next] == slot.literal)
            {
                ++next;
            }
            result.push_back(slot.literal);
            continue;
        }
        std::uint32_t placed = blank_;
        while (next < input.size())
        {
            const auto candidate = input[next++];
            if (candidate == blank_)
            {
                break;
            }
            if (accepts(slot, candidate))
            {
                placed = convert_case(slot, candidate);
                break;
            }
        }
        result.push_back(placed);
    }
    return encode(result);
}

std::optional<std::pair<std::string, std::size_t>>
    input_mask::edit(const std::string& masked, std::size_t start,
                     std::size_t end, const std::string& inserted,
                     bool backward) const
{
    auto text = decode(format(masked));
    const auto size = positions_.size();
    start = std::min(start, size);
    end = std::min(std::max(end, start), size);
    const auto is_literal = [this](std::size_t index) {
        return positions_[index].kind == category::literal;
    };

    bool removed_input = false;
    for (std::size_t i = start; i < end; ++i)
    {
        if (!is_literal(i))
        {
            text[i] = blank_;
            removed_input = true;
        }
    }
    const auto characters = decode(inserted);
    std::size_t cursor = start;
    if (characters.empty())
    {
        if (!removed_input)
        {
            if (backward)
            {
                std::size_t index = start;
                while (index > 0 && is_literal(index - 1))
                {
                    --index;
                }
                if (index > 0)
                {
                    text[index - 1] = blank_;
                    cursor = index - 1;
                }
                else
                {
                    cursor = 0;
                }
            }
            else
            {
                std::size_t index = end;
                while (index < size && is_literal(index))
                {
                    ++index;
                }
                if (index < size)
                {
                    text[index] = blank_;
                }
            }
        }
        return std::pair{encode(text), cursor};
    }

    std::size_t index = start;
    for (const auto character : characters)
    {
        while (index < size && is_literal(index) &&
               positions_[index].literal != character)
        {
            ++index;
        }
        if (index >= size)
        {
            break;
        }
        const auto& slot = positions_[index];
        if (slot.kind == category::literal)
        {
            ++index;
            continue;
        }
        if (character == blank_)
        {
            text[index++] = blank_;
            continue;
        }
        if (!accepts(slot, character))
        {
            return std::nullopt;
        }
        text[index++] = convert_case(slot, character);
    }
    while (index < size && is_literal(index))
    {
        ++index;
    }
    return std::pair{encode(text), index};
}

std::string input_mask::strip(const std::string& masked) const
{
    const auto text = decode(masked);
    std::vector<std::uint32_t> result;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const bool literal =
            i < positions_.size() && positions_[i].kind == category::literal;
        if (literal || text[i] != blank_)
        {
            result.push_back(text[i]);
        }
    }
    return encode(result);
}

std::size_t input_mask::first_blank(const std::string& masked) const
{
    const auto text = decode(masked);
    for (std::size_t i = 0; i < text.size() && i < positions_.size(); ++i)
    {
        if (positions_[i].kind != category::literal && text[i] == blank_)
        {
            return i;
        }
    }
    return positions_.size();
}

bool input_mask::is_acceptable(const std::string& masked) const
{
    const auto text = decode(masked);
    if (text.size() != positions_.size())
    {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const auto& slot = positions_[i];
        if (slot.kind == category::literal)
        {
            if (text[i] != slot.literal)
            {
                return false;
            }
        }
        else if (text[i] == blank_)
        {
            if (slot.required)
            {
                return false;
            }
        }
        else if (!accepts(slot, text[i]))
        {
            return false;
        }
    }
    return true;
}

} // namespace circle::detail
