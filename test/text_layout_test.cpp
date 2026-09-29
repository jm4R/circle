#include "private/text_layout.hpp"

#include <include/core/SkFontTypes.h>

#include <circle/runtime.hpp>
#include <circle/text.hpp>

#include <catch2/catch.hpp>

using namespace circle;
using detail::text_layout;
using detail::text_wrap;

namespace {

SkFont test_font()
{
    circle::font value;
    value.pixel_size = 16;
    auto result = detail::make_sk_font(value);
    REQUIRE(result);
    return *result;
}

float measure(const SkFont& font, const std::string& value)
{
    return font.measureText(value.c_str(), value.size(), SkTextEncoding::kUTF8);
}

constexpr float unlimited = std::numeric_limits<float>::infinity();

} // namespace

TEST_CASE("text layout covers every byte and keeps empty paragraphs")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;

    layout.layout("", font, text_wrap::none, unlimited, 0);
    REQUIRE(layout.lines().size() == 1);
    REQUIRE(layout.lines()[0].start == 0);
    REQUIRE(layout.lines()[0].end == 0);

    layout.layout("ab cd\nef\n", font, text_wrap::none, unlimited, 0);
    const auto& lines = layout.lines();
    REQUIRE(lines.size() == 3);
    REQUIRE(lines[0].start == 0);
    REQUIRE(lines[0].end == 5);
    REQUIRE(lines[1].start == 6);
    REQUIRE(lines[1].end == 8);
    REQUIRE(lines[2].start == 9);
    REQUIRE(lines[2].end == 9);
    REQUIRE(layout.x_at(5) == Approx(measure(font, "ab cd")));
    REQUIRE(layout.x_at(6) == 0);
    REQUIRE(layout.line_at(5) == 0);
    REQUIRE(layout.line_at(6) == 1);
    REQUIRE(layout.natural_width() == Approx(measure(font, "ab cd")));
}

TEST_CASE("text layout advances glyphs like SkFont::measureText")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const std::string value = "zażółć 🙂 gęślą";
    layout.layout(value, font, text_wrap::none, unlimited, 0);
    REQUIRE(layout.x_at(value.size()) == Approx(measure(font, value)));
}

TEST_CASE("text layout word wrap breaks after whitespace")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const float width = measure(font, "aaa b");

    layout.layout("aaa bbb", font, text_wrap::word, width, 0);
    const auto& lines = layout.lines();
    REQUIRE(lines.size() == 2);
    REQUIRE(lines[0].start == 0);
    REQUIRE(lines[0].end == 4);
    REQUIRE(lines[0].wrapped);
    REQUIRE(lines[0].width == Approx(measure(font, "aaa")));
    REQUIRE(lines[1].start == 4);
    REQUIRE_FALSE(lines[1].wrapped);
    REQUIRE(layout.line_at(4) == 1);
    REQUIRE(layout.natural_width() == Approx(measure(font, "aaa bbb")));

    layout.layout("aaaaaaaa", font, text_wrap::word, width, 0);
    REQUIRE(layout.lines().size() == 1);
}

TEST_CASE("text layout wraps anywhere or falls back from word boundaries")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const float width = measure(font, "bbb") + 0.5f;

    layout.layout("bbbbbbb", font, text_wrap::anywhere, width, 0);
    REQUIRE(layout.lines().size() == 3);
    REQUIRE(layout.lines()[0].end == 3);
    REQUIRE(layout.lines()[1].end == 6);

    layout.layout("a bbbbbb", font, text_wrap::word_or_anywhere, width, 0);
    const auto& lines = layout.lines();
    REQUIRE(lines.size() == 3);
    REQUIRE(lines[0].end == 2);
    REQUIRE(lines[1].start == 2);
    REQUIRE(lines[1].end == 5);
}

TEST_CASE("text layout expands tabs to tab stops and finds nearest bytes")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    layout.layout("a\tb", font, text_wrap::none, unlimited, 80);
    REQUIRE(layout.x_at(2) == Approx(80));

    int runs = 0;
    layout.for_each_run(0, [&](std::size_t start, std::size_t end, float x) {
        ++runs;
        if (start == 2)
        {
            REQUIRE(end == 3);
            REQUIRE(x == Approx(80));
        }
    });
    REQUIRE(runs == 2);

    REQUIRE(layout.byte_at(0, 0) == 0);
    REQUIRE(layout.byte_at(0, 78) == 2);
    REQUIRE(layout.byte_at(0, 1000) == 3);
}

TEST_CASE("text supports the QML wrap modes")
{
    runtime host_runtime;
    text label;
    label.font.pixel_size = 16;
    label.value = "aaaaaaa";
    const auto single_line = *label.implicit_height;

    label.wrap_mode = text::word_wrap;
    label.width = *label.implicit_width / 2;
    REQUIRE(label.implicit_height == single_line);

    label.wrap_mode = text::wrap_anywhere;
    REQUIRE(label.implicit_height > single_line);

    label.wrap_mode = text::wrap;
    REQUIRE(label.implicit_height > single_line);
}
