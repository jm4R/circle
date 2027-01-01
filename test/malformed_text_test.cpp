#include "private/display_text.hpp"

#include <circle/controls/button.hpp>
#include <circle/controls/label.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/utils/utf8.hpp>

#include <catch2/catch.hpp>

#include <string>
#include <vector>

using namespace circle;

namespace {

const std::string replacement = "\xef\xbf\xbd";
const std::string nul(1, '\0');

const std::vector<std::string> malformed{"a\xff b",   // no such byte
                                         "\xfe\x80",  // no such lead
                                         "\xe2\x82",  // cut three-byte sequence
                                         "x\xf0\x9f", // cut four-byte sequence
                                         "\xed\xa0\x80", // surrogate
                                         "\xc0\xaf", // longer than necessary
                                         "\x80\x80 text", // only continuations
                                         "a" + nul + "b",   nul,
                                         nul + nul + "\xff"};

} // namespace

TEST_CASE("Stepping over UTF-8 always advances", "[utf8]")
{
    for (const auto& value : malformed)
    {
        std::size_t steps = 0;
        for (std::size_t at = 0; at < value.size(); ++steps)
        {
            const auto next = utf8::next_codepoint(value, at);
            REQUIRE(next > at);
            at = next;
        }
        CHECK(steps <= value.size());
    }
}

TEST_CASE("Displayed text replaces malformed bytes and omits NUL", "[utf8]")
{
    CHECK(detail::display_text("zażółć 😀 " + replacement) ==
          "zażółć 😀 " + replacement);
    CHECK(detail::display_text("a\xff b") == "a" + replacement + " b");
    CHECK(detail::display_text("x\xe2\x82") == "x" + replacement + replacement);
    CHECK(detail::display_text("a" + nul + "b") == "ab");
    CHECK(detail::display_text(nul).empty());
    CHECK(detail::display_text("").empty());
}

TEST_CASE("Sanitizing text keeps what follows NUL", "[utf8]")
{
    CHECK(utf8::sanitize("a" + nul + "b\xff" + "c") == "abc");
}

TEST_CASE("Items show malformed text", "[utf8]")
{
    runtime host;
    scene view{host, 200, 200};
    raster_target target{200, 200};
    auto& root = *view.content_item();
    const auto plain = root.add<text>();
    const auto wrapped = root.add<text>();
    wrapped->wrap_mode = text::wrap;
    wrapped->width = 30;
    const auto elided = root.add<text>();
    elided->elide = text::elide_middle;
    elided->width = 30;
    const auto upper = root.add<label>();
    upper->font.capitalization = font::all_uppercase;
    const auto press = root.add<button>();
    const auto field = root.add<text_field>();
    const auto area = root.add<text_area>();
    for (const auto& value : malformed)
    {
        for (const auto& shown : {value, value + " and more text"})
        {
            plain->text = wrapped->text = elided->text = upper->text = shown;
            press->text = field->text = area->text = shown;
            REQUIRE(view.render(target) == render_result::rendered);
        }
    }
    plain->text = "a" + nul + "b";
    const auto with_nul = *plain->implicit_width;
    plain->text = "ab";
    CHECK(*plain->implicit_width == with_nul);
}
