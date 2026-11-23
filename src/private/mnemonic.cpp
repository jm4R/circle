#include "private/mnemonic.hpp"

#include "private/text_shaping.hpp"

#include <circle/utils/utf8.hpp>

namespace circle::detail {

mnemonic_text parse_mnemonic(const std::string& text)
{
    mnemonic_text result;
    result.display.reserve(text.size());
    for (std::size_t offset = 0; offset < text.size();)
    {
        if (text[offset] != '&' || offset + 1 >= text.size())
        {
            const auto next = utf8::next_codepoint(text, offset);
            result.display.append(text, offset, next - offset);
            offset = next;
            continue;
        }
        if (text[offset + 1] == '&')
        {
            result.display.push_back('&');
            offset += 2;
            continue;
        }
        const auto start = offset + 1;
        const auto next = utf8::next_codepoint(text, start);
        if (result.underline_start == mnemonic_text::none)
        {
            result.underline_start = result.display.size();
            result.underline_end = result.underline_start + (next - start);
            result.key = mnemonic_key_of(utf8::decode_codepoint(text, start));
        }
        result.display.append(text, start, next - start);
        offset = next;
    }
    return result;
}

std::uint32_t mnemonic_key_of(std::uint32_t code_point)
{
    if (code_point >= 'A' && code_point <= 'Z')
    {
        return code_point - 'A' + 'a';
    }
    if ((code_point >= 'a' && code_point <= 'z') ||
        (code_point >= '0' && code_point <= '9'))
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
