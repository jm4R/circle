#include "private/mnemonic.hpp"

#include "private/text_shaping.hpp"

#include <circle/utils/utf8.hpp>

namespace circle::detail {

mnemonic_text parse_mnemonic(const std::string& text)
{
    // The display follows Qt Quick's mnemonic label: an ampersand is shown
    // when another one follows it and dropped otherwise, so "a&&&b" shows
    // "a&&b" and a trailing ampersand disappears. The key follows
    // QKeySequence::mnemonic, which skips "&&" pairs.
    mnemonic_text result;
    result.display.reserve(text.size());
    for (std::size_t offset = 0; offset < text.size();)
    {
        const bool marker = text[offset] == '&' && (offset + 1 == text.size() ||
                                                    text[offset + 1] != '&');
        if (!marker)
        {
            const auto next = utf8::next_codepoint(text, offset);
            result.display.append(text, offset, next - offset);
            offset = next;
            continue;
        }
        const auto start = offset + 1;
        if (start < text.size() &&
            result.underline_start == mnemonic_text::none &&
            (offset == 0 || text[offset - 1] != '&'))
        {
            result.underline_start = result.display.size();
            result.underline_end = result.underline_start +
                                   (utf8::next_codepoint(text, start) - start);
        }
        offset = start;
    }
    for (std::size_t offset = 0; offset + 1 < text.size(); ++offset)
    {
        if (text[offset] != '&')
        {
            continue;
        }
        if (text[offset + 1] == '&')
        {
            ++offset;
            continue;
        }
        result.key = mnemonic_key_of(utf8::decode_codepoint(text, offset + 1));
        break;
    }
    return result;
}

std::uint32_t mnemonic_key_of(std::uint32_t code_point)
{
    if (code_point >= 'A' && code_point <= 'Z')
    {
        return code_point - 'A' + 'a';
    }
    if (code_point >= ' ' && code_point <= '~')
    {
        return code_point;
    }
    // Above the ASCII range but below SDL's scancode-derived key codes.
    if (code_point < 0xa0 || code_point > 0x10ffff)
    {
        return 0;
    }
    return upper_case(code_point);
}

} // namespace circle::detail
