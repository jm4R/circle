#pragma once

#include <circle/export.hpp>

#include <cstddef>
#include <cstdint>
#include <string>

namespace circle::utf8 {

// Returns byte offset of the start of the previous UTF-8 code point.
CIRCLE_API std::size_t prev_codepoint(const std::string& s, std::size_t pos);

// Returns byte offset just past the current UTF-8 code point.
CIRCLE_API std::size_t next_codepoint(const std::string& s, std::size_t pos);

// Decode the UTF-32 code point starting at s[pos].
// Returns 0 past end, SDL_INVALID_UNICODE_CODEPOINT on malformed input.
CIRCLE_API std::uint32_t decode_codepoint(const std::string& s,
                                          std::size_t pos);

// Returns true if the code point is a "word" character (alnum, '_', non-ASCII).
CIRCLE_API bool is_word_codepoint(std::uint32_t cp);

// Strip NUL and invalid UTF-8 sequences, keeping only well-formed code points.
CIRCLE_API std::string sanitize(const std::string& input);

// Number of UTF-16 code units encoding s[0, byte_end). Text positions in the
// QML-compatible editing API are expressed in these units, like QString.
CIRCLE_API int utf16_length(const std::string& s, std::size_t byte_end);
CIRCLE_API int utf16_length(const std::string& s);

// Byte offset of the code point boundary at or before the given UTF-16
// position, clamped to [0, s.size()].
CIRCLE_API std::size_t byte_offset_for_utf16(const std::string& s,
                                             int position);

} // namespace circle::utf8
