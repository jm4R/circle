#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace circle::detail {

// Text with Qt mnemonic markup: "&File" shows "File" with "F" underlined and
// Alt+F as its mnemonic; "&&" is a literal ampersand.
struct mnemonic_text
{
    static constexpr std::size_t none = static_cast<std::size_t>(-1);

    std::string display;
    // Byte range of the underlined code point in display, or none.
    std::size_t underline_start{none};
    std::size_t underline_end{none};
    // mnemonic_key_of() the marked character, or 0 without a usable mnemonic.
    std::uint32_t key{};
};

mnemonic_text parse_mnemonic(const std::string& text);

// Case-insensitive key for a mnemonic character or a pressed key: printable
// ASCII with letters in lower case, and other printable characters (as in
// Qt's QKeySequence::mnemonic) in upper case; 0 for anything else.
std::uint32_t mnemonic_key_of(std::uint32_t code_point);

} // namespace circle::detail
