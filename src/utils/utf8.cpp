#include <circle/utils/utf8.hpp>

#include <SDL3/SDL_stdinc.h>

#include <cctype>

namespace circle::utf8 {

std::size_t prev_codepoint(const std::string& s, std::size_t pos)
{
    if (pos == 0)
        return 0;
    const char* start = s.c_str();
    const char* ptr = start + pos;
    SDL_StepBackUTF8(start, &ptr);
    return static_cast<std::size_t>(ptr - start);
}

std::size_t next_codepoint(const std::string& s, std::size_t pos)
{
    if (pos >= s.size())
        return s.size();
    const char* ptr = s.c_str() + pos;
    std::size_t remaining = s.size() - pos;
    SDL_StepUTF8(&ptr, &remaining);
    return static_cast<std::size_t>(ptr - s.c_str());
}

std::uint32_t decode_codepoint(const std::string& s, std::size_t pos)
{
    if (pos >= s.size())
        return 0;
    const char* ptr = s.c_str() + pos;
    std::size_t remaining = s.size() - pos;
    return SDL_StepUTF8(&ptr, &remaining);
}

bool is_word_codepoint(std::uint32_t cp)
{
    if (cp == '_')
        return true;
    if (cp == SDL_INVALID_UNICODE_CODEPOINT)
        return false;
    // ASCII fast path
    if (cp < 0x80)
        return std::isalnum(static_cast<unsigned char>(cp));
    // Treat non-ASCII as word chars (covers Polish ż/ł/ś etc.)
    return cp > 0x7F;
}

std::string sanitize(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    const char* ptr = input.c_str();
    std::size_t remaining = input.size();
    while (remaining > 0)
    {
        Uint32 cp = SDL_StepUTF8(&ptr, &remaining);
        if (cp == 0)
            break;
        if (cp != SDL_INVALID_UNICODE_CODEPOINT)
        {
            char buf[4];
            char* end = SDL_UCS4ToUTF8(cp, buf);
            out.append(buf, static_cast<std::size_t>(end - buf));
        }
    }
    return out;
}

} // namespace circle::utf8
