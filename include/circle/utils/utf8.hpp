#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace circle::utf8 {

// Returns byte offset of the start of the previous UTF-8 code point.
std::size_t prev_codepoint(const std::string& s, std::size_t pos);

// Returns byte offset just past the current UTF-8 code point.
std::size_t next_codepoint(const std::string& s, std::size_t pos);

// Decode the UTF-32 code point starting at s[pos].
// Returns 0 past end, SDL_INVALID_UNICODE_CODEPOINT on malformed input.
std::uint32_t decode_codepoint(const std::string& s, std::size_t pos);

// Returns true if the code point is a "word" character (alnum, '_', non-ASCII).
bool is_word_codepoint(std::uint32_t cp);

// Strip invalid UTF-8 sequences, keeping only well-formed code points.
std::string sanitize(const std::string& input);

} // namespace circle::utf8
