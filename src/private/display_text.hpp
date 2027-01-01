#pragma once

#include <circle/utils/utf8.hpp>

#include <SDL3/SDL_stdinc.h>

#include <cstddef>
#include <string>

namespace circle::detail {

// The text with U+FFFD for malformed UTF-8 and without NUL, so that every
// later step agrees about its code points. Qt paints nothing for NUL either.
inline std::string display_text(const std::string& input)
{
    std::string result;
    std::size_t copied = 0;
    for (std::size_t at = 0; at < input.size();)
    {
        const auto next = utf8::next_codepoint(input, at);
        const auto value = utf8::decode_codepoint(input, at);
        const bool nul = value == 0;
        // U+FFFD in the input itself is valid.
        const bool malformed =
            value == SDL_INVALID_UNICODE_CODEPOINT && next - at != 3;
        if (nul || malformed)
        {
            result.append(input, copied, at - copied);
            result += malformed ? "\xef\xbf\xbd" : "";
            copied = next;
        }
        at = next;
    }
    if (copied == 0)
    {
        return input;
    }
    return result.append(input, copied);
}

} // namespace circle::detail
