#include "private/text_capitalization.hpp"
#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include "private/context_access.hpp"

#include <include/core/SkCanvas.h>
#include <include/core/SkFontTypes.h>
#include <include/core/SkSurface.h>

#include <circle/runtime.hpp>
#include <circle/text.hpp>
#include <circle/utils/utf8.hpp>

#include <catch2/catch.hpp>

using namespace circle;
using detail::text_layout;
using detail::text_wrap;

TEST_CASE("Font uses the QML default weight")
{
    circle::font value;
    REQUIRE(*value.weight == font_weight::normal);
}

TEST_CASE("Font capitalization preserves source text and handles Unicode")
{
    REQUIRE(detail::capitalize_text("zażółć gęślą ß", font::all_uppercase) ==
            "ZAŻÓŁĆ GĘŚLĄ SS");
    REQUIRE(detail::capitalize_text("ŻÓŁW Σ", font::all_lowercase) == "żółw σ");
    REQUIRE(detail::capitalize_text("żółw gęś", font::capitalize) ==
            "Żółw Gęś");
    REQUIRE(detail::capitalize_text("don't stop", font::capitalize) ==
            "Don't Stop");
    REQUIRE(detail::capitalize_text("don’t stop", font::capitalize) ==
            "Don’t Stop");
    REQUIRE(detail::capitalize_text("'hello' ‘world’", font::capitalize) ==
            "'Hello' ‘World’");
    runtime host_runtime;
    trackable<circle::text> label;
    label->text = "a";
    trackable<circle::text> comparison;
    comparison->text = "A";
    label->font.capitalization = font::all_uppercase;
    REQUIRE(label->text == "a");
    REQUIRE(*label->implicit_width == Approx(*comparison->implicit_width));
}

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

    layout.layout(std::string{}, font, text_wrap::none, unlimited, 0);
    REQUIRE(layout.line_count() == 1);
    REQUIRE(layout.line(0).start == 0);
    REQUIRE(layout.line(0).end == 0);

    layout.layout("ab cd\nef\n", font, text_wrap::none, unlimited, 0);
    const auto lines = [&](std::size_t index) { return layout.line(index); };
    REQUIRE(layout.line_count() == 3);
    REQUIRE(lines(0).start == 0);
    REQUIRE(lines(0).end == 5);
    REQUIRE(lines(1).start == 6);
    REQUIRE(lines(1).end == 8);
    REQUIRE(lines(2).start == 9);
    REQUIRE(lines(2).end == 9);
    REQUIRE(layout.x_at(5) == Approx(measure(font, "ab cd")));
    REQUIRE(layout.x_at(6) == 0);
    REQUIRE(layout.line_at(5) == 0);
    REQUIRE(layout.line_at(6) == 1);
    REQUIRE(layout.natural_width() == Approx(measure(font, "ab cd")));
}

TEST_CASE("text layout advances glyphs like the shaped line")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const std::string value = "zażółć 🙂 gęślą";
    layout.layout(value, font, text_wrap::none, unlimited, 0);
    const auto shaped = detail::shape_line(value, font, false);
    REQUIRE(layout.x_at(value.size()) == Approx(shaped.width));
    REQUIRE(layout.natural_width() == Approx(shaped.width).margin(0.01));
}

TEST_CASE("text layout word wrap breaks after whitespace")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const float width = measure(font, "aaa b");

    layout.layout("aaa bbb", font, text_wrap::word, width, 0);
    const auto lines = [&](std::size_t index) { return layout.line(index); };
    REQUIRE(layout.line_count() == 2);
    REQUIRE(lines(0).start == 0);
    REQUIRE(lines(0).end == 4);
    REQUIRE(lines(0).wrapped);
    REQUIRE(lines(0).width == Approx(measure(font, "aaa")));
    REQUIRE(lines(1).start == 4);
    REQUIRE_FALSE(lines(1).wrapped);
    REQUIRE(layout.line_at(4) == 1);
    REQUIRE(layout.natural_width() == Approx(measure(font, "aaa bbb")));

    layout.layout("aaaaaaaa", font, text_wrap::word, width, 0);
    REQUIRE(layout.line_count() == 1);
}

TEST_CASE("text layout leaves hanging trailing spaces out of the content width")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const auto width_of = [&](const std::string& value) {
        layout.layout(value, font, text_wrap::none, unlimited, 0);
        return layout.content_width();
    };
    const float words = width_of("word word");
    const float with_space = width_of("word word ");
    const float with_spaces = width_of("word word     ");
    REQUIRE(with_space > words);

    layout.layout("word word ", font, text_wrap::word, words + 0.5f, 0);
    REQUIRE(layout.line_count() == 1);
    REQUIRE(layout.content_width() == Approx(words));
    REQUIRE(layout.line(0).width == Approx(words));
    REQUIRE(layout.x_at(9) == Approx(words));
    REQUIRE(layout.x_at(10) == Approx(words + 0.5f));
    REQUIRE(layout.natural_width() == Approx(with_space));

    layout.layout("word word     ", font, text_wrap::word, with_space + 0.5f,
                  0);
    REQUIRE(layout.content_width() == Approx(words));

    layout.layout("word word     ", font, text_wrap::word, with_spaces + 0.5f,
                  0);
    REQUIRE(layout.content_width() == Approx(with_spaces));
    REQUIRE(layout.x_at(14) == Approx(with_spaces));

    const float only_spaces = width_of("        ");
    layout.layout("        ", font, text_wrap::word, only_spaces / 2, 0);
    REQUIRE(layout.content_width() == Approx(only_spaces));
    REQUIRE(layout.x_at(8) == Approx(only_spaces));
}

TEST_CASE("text layout wraps anywhere or falls back from word boundaries")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const float width = measure(font, "bbb") + 0.5f;

    layout.layout("bbbbbbb", font, text_wrap::anywhere, width, 0);
    REQUIRE(layout.line_count() == 3);
    REQUIRE(layout.line(0).end == 3);
    REQUIRE(layout.line(1).end == 6);

    layout.layout("a bbbbbb", font, text_wrap::word_or_anywhere, width, 0);
    const auto lines = [&](std::size_t index) { return layout.line(index); };
    REQUIRE(layout.line_count() == 3);
    REQUIRE(lines(0).end == 2);
    REQUIRE(lines(1).start == 2);
    REQUIRE(lines(1).end == 5);
}

TEST_CASE("text layout expands tabs to tab stops and finds nearest bytes")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    layout.layout("a\tb", font, text_wrap::none, unlimited, 80);
    REQUIRE(layout.x_at(2) == Approx(80));

    std::vector<float> runs;
    layout.for_each_run(0,
                        [&](const SkTextBlob&, float x) { runs.push_back(x); });
    REQUIRE(runs.size() == 2);
    REQUIRE(runs[0] == 0);
    REQUIRE(runs[1] == Approx(80));

    REQUIRE(layout.byte_at(0, 0) == 0);
    REQUIRE(layout.byte_at(0, 78) == 2);
    REQUIRE(layout.byte_at(0, 1000) == 3);
}

TEST_CASE("text supports the QML wrap modes")
{
    runtime host_runtime;
    trackable<text> label;
    label->font.pixel_size = 16;
    label->text = "aaaaaaa";
    const auto single_line = *label->implicit_height;

    label->wrap_mode = text::word_wrap;
    label->width = *label->implicit_width / 2;
    REQUIRE(label->implicit_height == single_line);

    label->wrap_mode = text::wrap_anywhere;
    REQUIRE(label->implicit_height > single_line);

    label->wrap_mode = text::wrap;
    REQUIRE(label->implicit_height > single_line);
}

TEST_CASE("Text exposes text through its public type alias")
{
    runtime host_runtime;
    trackable<circle::text> label;
    label->text = "Circle";
    REQUIRE(label->implicit_width > 0);
    REQUIRE(&label->text == &label->text);
    label->text = "Qt";
    REQUIRE(label->text == "Qt");
}

TEST_CASE("Text fits its font without changing the requested font")
{
    runtime host_runtime;
    trackable<circle::text> label;
    label->font.pixel_size = 72;
    label->text = "Circle";
    const auto natural_width = *label->implicit_width;
    label->width = natural_width / 2;
    label->height = 100;
    label->minimum_pixel_size = 10;
    label->font_size_mode = text::fit;
    REQUIRE(*label->implicit_width <= *label->width + .01f);
    REQUIRE(label->font.pixel_size == 72);
    label->font_size_mode = text::fixed_size;
    REQUIRE(*label->implicit_width == Approx(natural_width));
    label->width = natural_width + 1;
    label->font_size_mode = text::fit;
    REQUIRE(*label->implicit_width == natural_width);
}

TEST_CASE("Text alignment and raised style affect rendered pixels")
{
    runtime host_runtime;
    trackable<circle::text> label;
    label->font.pixel_size = 20;
    label->text = "Circle";
    label->color = white;
    label->width = 160;
    label->height = 80;
    const auto bounds = [&] {
        auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(160, 80));
        surface->getCanvas()->clear(SK_ColorTRANSPARENT);
        gfx::context ctx;
        ctx.canvas = surface->getCanvas();
        gfx::runtime_of(ctx) = &host_runtime;
        label->render(ctx);
        std::vector<SkColor> pixels(160 * 80);
        REQUIRE(surface->readPixels(surface->imageInfo(), pixels.data(),
                                    160 * 4, 0, 0));
        int left = 160;
        int top = 80;
        int bottom = 0;
        for (int y = 0; y < 80; ++y)
        {
            for (int x = 0; x < 160; ++x)
            {
                if (SkColorGetA(pixels[y * 160 + x]))
                {
                    left = std::min(left, x);
                    top = std::min(top, y);
                    bottom = std::max(bottom, y);
                }
            }
        }
        return std::array<int, 3>{left, top, bottom};
    };
    const auto initial = bounds();
    label->horizontal_alignment = align_right;
    label->vertical_alignment = align_bottom;
    const auto aligned = bounds();
    REQUIRE(aligned[0] > initial[0] + 50);
    REQUIRE(aligned[1] > initial[1] + 30);
    label->style = text::raised;
    label->style_color = red;
    REQUIRE(bounds()[2] == aligned[2] + 1);
}

TEST_CASE("text layout updates only changed paragraphs consistently")
{
    runtime host_runtime;
    const auto font = test_font();
    const std::string words[] = {"alpha ", "be ", "\n",   "gamma\t",
                                 "żółw ",  "x",   "\n\n", "longerwordhere "};
    for (const auto wrap :
         {text_wrap::none, text_wrap::word, text_wrap::word_or_anywhere})
    {
        text_layout incremental;
        std::string text = "first line\nsecond line\nthird";
        incremental.layout(text, font, wrap, 60, 40);
        unsigned seed = 7;
        const auto next = [&seed](unsigned bound) {
            seed = seed * 1103515245u + 12345u;
            return (seed >> 8) % bound;
        };
        for (int step = 0; step < 300; ++step)
        {
            // Edits at code point boundaries: insertions and removals of
            // whole words, sometimes across line breaks.
            std::vector<std::size_t> boundaries;
            for (std::size_t offset = 0; offset <= text.size();
                 offset = offset == text.size()
                              ? offset + 1
                              : circle::utf8::next_codepoint(text, offset))
            {
                boundaries.push_back(offset);
            }
            auto first = boundaries[next(boundaries.size())];
            auto last = boundaries[next(boundaries.size())];
            if (first > last)
            {
                std::swap(first, last);
            }
            if (next(2) == 0 || last - first > 12)
            {
                last = first;
            }
            text.replace(first, last - first, words[next(8)]);

            incremental.update(text, font, wrap, 60, 40);
            text_layout fresh;
            fresh.layout(text, font, wrap, 60, 40);
            REQUIRE(incremental.line_count() == fresh.line_count());
            for (std::size_t line = 0; line < fresh.line_count(); ++line)
            {
                const auto expected = fresh.line(line);
                const auto actual = incremental.line(line);
                REQUIRE(actual.start == expected.start);
                REQUIRE(actual.end == expected.end);
                REQUIRE(actual.wrapped == expected.wrapped);
                REQUIRE(actual.width == Approx(expected.width));
                REQUIRE(incremental.x_at(expected.end) ==
                        Approx(fresh.x_at(expected.end)));
            }
            REQUIRE(incremental.natural_width() ==
                    Approx(fresh.natural_width()));
        }
    }
}

// The values of QFont::Weight.
TEST_CASE("font weights select the typeface weight")
{
    CHECK(static_cast<int>(font_weight::light) == 300);
    CHECK(static_cast<int>(font_weight::black) == 900);
    runtime host_runtime;
    circle::font value;
    value.weight = font_weight::extra_bold;
    const auto extra_bold = host_runtime.fonts().get(value).typeface;
    value.weight = font_weight::normal;
    const auto normal = host_runtime.fonts().get(value).typeface;
    CHECK(extra_bold != normal);
    value.bold = true;
    CHECK(host_runtime.fonts().get(value).typeface != normal);
}
