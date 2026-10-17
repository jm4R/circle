#include "private/mnemonic.hpp"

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
            auto symbol = static_cast<unsigned char>(text[start]);
            if (next - start == 1 && ((symbol >= 'a' && symbol <= 'z') ||
                                      (symbol >= '0' && symbol <= '9')))
            {
                result.key = symbol;
            }
            else if (next - start == 1 && symbol >= 'A' && symbol <= 'Z')
            {
                result.key = symbol - 'A' + 'a';
            }
        }
        result.display.append(text, start, next - start);
        offset = next;
    }
    return result;
}

} // namespace circle::detail
