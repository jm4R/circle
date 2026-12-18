// International text fixtures: rendering, carets, wrapping and editing must
// agree on one shaped model. Cases that need a script the machine has no
// font for only check font-independent behavior (bidi order, segmentation).

#include "private/control_paint.hpp"
#include "private/font_fallback.hpp"
#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/text_edit.hpp>
#include <circle/text_input.hpp>

#include <include/core/SkFontMetrics.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkTextBlob.h>

#include <catch2/catch.hpp>

#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace circle;
using namespace circle::detail;

namespace {

SkFont latin_font()
{
    circle::font value;
    value.pixel_size = 16;
    auto result = make_sk_font(value);
    REQUIRE(result);
    return *result;
}

bool has_font_for(SkUnichar character)
{
    auto manager = fallback_font_manager();
    return manager && sk_sp<SkTypeface>(manager->matchFamilyStyleCharacter(
                          nullptr, SkFontStyle(), nullptr, 0, character));
}

std::vector<SkGlyphID> glyphs_of(const SkTextBlob& blob)
{
    std::vector<SkGlyphID> result;
    SkTextBlob::Iter iterator{blob};
    SkTextBlob::Iter::Run run;
    while (iterator.next(&run))
    {
        result.insert(result.end(), run.fGlyphIndices,
                      run.fGlyphIndices + run.fGlyphCount);
    }
    return result;
}

std::size_t line_count(const std::string& value, float width)
{
    text_layout layout;
    layout.layout(value, latin_font(), text_wrap::word, width, 0);
    return layout.line_count();
}

} // namespace

TEST_CASE("Conformance: combining marks form one caret stop")
{
    runtime host_runtime;
    // Vietnamese "ệ" as e + circumflex + dot below, between two letters.
    const std::string value = "a"
                              "e\xcc\x82\xcc\xa3"
                              "b";
    const auto flags = segment_text(value);
    REQUIRE((flags[1] & grapheme_start));
    REQUIRE_FALSE((flags[2] & grapheme_start));
    REQUIRE_FALSE((flags[4] & grapheme_start));
    REQUIRE((flags[6] & grapheme_start));
    REQUIRE(next_grapheme(value, 1) == 6);
    REQUIRE(previous_grapheme(value, 6) == 1);

    text_layout layout;
    layout.layout(value, latin_font(), text_wrap::none,
                  std::numeric_limits<float>::infinity(), 0);
    REQUIRE(layout.x_at(6) > layout.x_at(1));
}

TEST_CASE("Conformance: emoji ZWJ sequences stay single clusters")
{
    runtime host_runtime;
    // Family: man, ZWJ, woman, ZWJ, girl.
    const std::string family = "\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9"
                               "\xe2\x80\x8d\xf0\x9f\x91\xa7";
    const std::string value = "x" + family + "y";
    REQUIRE(next_grapheme(value, 1) == 1 + family.size());
    REQUIRE(previous_grapheme(value, 1 + family.size()) == 1);

    if (text_shaping_available() && has_font_for(0x1f468))
    {
        const auto line = shape_line(family, latin_font(), false);
        REQUIRE(line.blob);
        // A color emoji font with the sequence draws it as one glyph.
        REQUIRE(glyphs_of(*line.blob).size() <= 5);
        REQUIRE(line.width > 0);
    }
}

TEST_CASE("Conformance: Arabic letters join and run right to left")
{
    runtime host_runtime;
    const std::string arabic = "\xd8\xb9\xd8\xb1\xd8\xa8\xd9\x8a"; // عربي
    REQUIRE(is_right_to_left(arabic));
    if (!text_shaping_available())
    {
        return;
    }
    const auto line = shape_line(arabic, latin_font(), true);
    REQUIRE(line.carets.front() == Approx(line.width));
    REQUIRE(line.carets.back() == Approx(0.0f).margin(0.01));
    if (has_font_for(0x0639))
    {
        // Contextual forms differ from the isolated glyphs of the same
        // characters shaped one at a time.
        std::vector<SkGlyphID> isolated;
        for (const std::string letter :
             {"\xd8\xb9", "\xd8\xb1", "\xd8\xa8", "\xd9\x8a"})
        {
            const auto single = shape_line(letter, latin_font(), true);
            REQUIRE(single.blob);
            const auto glyphs = glyphs_of(*single.blob);
            isolated.insert(isolated.end(), glyphs.begin(), glyphs.end());
        }
        auto joined = glyphs_of(*line.blob);
        std::reverse(joined.begin(), joined.end());
        REQUIRE(joined != isolated);
    }
}

TEST_CASE("Conformance: mixed-direction text keeps logical carets visual")
{
    runtime host_runtime;
    if (!text_shaping_available())
    {
        return;
    }
    // "abc " + Hebrew alef bet gimel + " 123", left-to-right paragraph.
    const std::string value = "abc \xd7\x90\xd7\x91\xd7\x92 123";
    const auto line = shape_line(value, latin_font(), false);
    // Logical code points: a b c ' ' א ב ג ' ' 1 2 3.
    REQUIRE(line.carets.size() == 12);
    REQUIRE(line.carets[1] > line.carets[0]);
    // The Hebrew word reads right to left: alef is right of gimel.
    REQUIRE(line.carets[4] > line.carets[6]);
    // Digits after it stay left to right but join the Hebrew run, so they
    // sit left of it and the caret after "3" is mid-line, not at the end.
    REQUIRE(line.carets[9] > line.carets[8]);
    REQUIRE(line.carets[11] > line.carets[9]);
    REQUIRE(line.carets[11] < line.carets[6]);

    // A Hebrew paragraph with an embedded number.
    const std::string hebrew = "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d 42";
    const auto rtl = shape_line(hebrew, latin_font(), true);
    REQUIRE(rtl.carets.front() == Approx(rtl.width));
    // "42" stays left to right inside the right-to-left paragraph.
    REQUIRE(rtl.carets[6] > rtl.carets[5]);
}

TEST_CASE("Conformance: CJK text wraps between ideographs")
{
    runtime host_runtime;
    const std::string japanese = "日本語の文章は空白なしで折り返します";
    const auto single = line_count(japanese, 10000);
    REQUIRE(single == 1);
    REQUIRE(line_count(japanese, 80) > 2);

    text_layout layout;
    layout.layout(japanese, latin_font(), text_wrap::word, 80, 0);
    for (std::size_t index = 0; index < layout.line_count(); ++index)
    {
        const auto line = layout.line(index);
        // Lines end on code point boundaries of three-byte ideographs.
        REQUIRE(line.start % 3 == 0);
        REQUIRE(line.end % 3 == 0);
    }
}

TEST_CASE("Conformance: missing characters fall back to other fonts")
{
    runtime host_runtime;
    if (!text_shaping_available() || !has_font_for(0x65e5))
    {
        SUCCEED("no fallback font for CJK on this machine");
        return;
    }
    const auto line = shape_line("日本", latin_font(), false);
    REQUIRE(line.blob);
    for (const auto glyph : glyphs_of(*line.blob))
    {
        REQUIRE(glyph != 0);
    }
}

TEST_CASE("Conformance: control labels use shaping and font fallback")
{
    runtime host_runtime;
    if (!text_shaping_available() || !has_font_for(0x65e5))
    {
        SUCCEED("no fallback font for CJK on this machine");
        return;
    }
    const auto line = shape_line("日本", latin_font(), false);
    REQUIRE(measure_text_width("日本", 16) == Approx(line.width));
    REQUIRE(measure_text_width("Save", 16) ==
            Approx(shape_line("Save", latin_font(), false).width));
}

TEST_CASE("Conformance: editing agrees with the shaped model")
{
    runtime host_runtime;
    scene view{400, 200};
    auto editor = view.content_item()->add<text_edit>();
    editor->width = 300;
    editor->height = 120;
    const std::string accented = "e\xcc\x81";
    editor->text = "a" + accented + "\xd7\x90\xd7\x91";
    editor->force_active_focus();
    editor->cursor_position = 1;
    key_event right{key_code::right};
    view.send_key_event(right);
    REQUIRE(*editor->cursor_position == 3);
    // Every caret stop maps to a rectangle and back.
    for (int position : {0, 1, 3, 4, 5})
    {
        const auto box = editor->position_to_rectangle(position);
        REQUIRE(editor->position_at(box.x, box.y + box.height / 2) == position);
    }
}

TEST_CASE("Text defaults to black like QML Text")
{
    circle::runtime host;
    trackable<circle::text> value;
    REQUIRE(*value->color == circle::black);
    REQUIRE(*value->style_color == circle::black);
}

TEST_CASE("Empty Text keeps the height of one line like QML")
{
    circle::runtime host;
    circle::scene view{200, 100};
    auto empty = view.content_item()->add<circle::text>();
    auto single = view.content_item()->add<circle::text>();
    single->text = "x";
    REQUIRE(*empty->implicit_width == 0);
    REQUIRE(*empty->implicit_height > 0);
    REQUIRE(*empty->implicit_height == Approx(*single->implicit_height));
}

TEST_CASE("Text line_count counts visible lines and notifies changes")
{
    circle::runtime host;
    circle::scene view{200, 100};
    auto label = view.content_item()->add<circle::text>();
    label->font.pixel_size = 14;
    REQUIRE(*label->line_count == 1);

    label->text = "a\nb\nc";
    REQUIRE(*label->line_count == 3);

    int notifications = 0;
    label->line_count.value_changed().connect([&] { ++notifications; });
    label->text = "The quick brown fox jumps";
    REQUIRE(*label->line_count == 1);
    const auto line_height = *label->implicit_height;
    label->wrap_mode = circle::text::word_wrap;
    label->width = 50;
    REQUIRE(*label->line_count == 5);
    REQUIRE(*label->implicit_height == 5 * line_height);

    label->text = "ab cd";
    label->wrap_mode = circle::text::wrap_anywhere;
    label->width = 1;
    REQUIRE(*label->line_count == 4);
    REQUIRE(notifications == 4);

    label->text = "";
    REQUIRE(*label->line_count == 1);
}

TEST_CASE("Text with a zero or negative width does not wrap")
{
    circle::runtime host;
    circle::scene view{200, 100};
    auto label = view.content_item()->add<circle::text>();
    label->font.pixel_size = 14;
    label->text = "ab cd";
    const auto line_height = *label->implicit_height;
    for (auto mode : {circle::text::word_wrap, circle::text::wrap_anywhere,
                      circle::text::wrap})
    {
        label->wrap_mode = mode;
        label->width = 1;
        REQUIRE(*label->line_count > 1);
        label->width = 0;
        REQUIRE(*label->line_count == 1);
        REQUIRE(*label->implicit_height == line_height);
        label->width = -10;
        REQUIRE(*label->line_count == 1);
    }
}

TEST_CASE("Text tabs advance to the next multiple of 80 pixels")
{
    circle::runtime host;
    circle::scene view{400, 100};
    auto tabs = view.content_item()->add<circle::text>();
    auto last = view.content_item()->add<circle::text>();
    for (auto* label : {tabs.get(), last.get()})
    {
        label->font.pixel_size = 14;
    }
    last->text = "d";
    tabs->text = "a\tb c\td";
    REQUIRE(*tabs->implicit_width == Approx(160 + *last->implicit_width));

    tabs->wrap_mode = circle::text::word_wrap;
    tabs->width = 45;
    REQUIRE(*tabs->line_count == 3);
}

TEST_CASE("Text maximum_line_count limits the lines and implicit size")
{
    circle::runtime host;
    circle::scene view{400, 100};
    auto label = view.content_item()->add<circle::text>();
    auto first = view.content_item()->add<circle::text>();
    auto second = view.content_item()->add<circle::text>();
    auto sentence = view.content_item()->add<circle::text>();
    for (auto* each : {label.get(), first.get(), second.get(), sentence.get()})
    {
        each->font.pixel_size = 14;
    }
    first->text = "a";
    second->text = "bbbb";
    sentence->text = "The quick brown fox jumps over";
    label->text = "a\nbbbb\nc\nd";
    const auto line_height = *first->implicit_height;
    REQUIRE(*label->maximum_line_count == std::numeric_limits<int>::max());
    REQUIRE(*label->line_count == 4);

    label->maximum_line_count = 2;
    REQUIRE(*label->line_count == 2);
    REQUIRE(*label->implicit_height == 2 * line_height);
    REQUIRE(*label->implicit_width == *second->implicit_width);

    label->maximum_line_count = 1;
    REQUIRE(*label->line_count == 1);
    REQUIRE(*label->implicit_width == *first->implicit_width);

    for (int unlimited : {0, -1})
    {
        label->maximum_line_count = unlimited;
        REQUIRE(*label->line_count == 4);
        REQUIRE(*label->implicit_height == 4 * line_height);
    }

    // Wrapped lines count too; the implicit width stays the unwrapped one.
    label->text = *sentence->text;
    label->wrap_mode = circle::text::word_wrap;
    label->width = 50;
    REQUIRE(*label->line_count > 2);
    label->maximum_line_count = 2;
    REQUIRE(*label->line_count == 2);
    REQUIRE(*label->implicit_height == 2 * line_height);
    REQUIRE(*label->implicit_width == *sentence->implicit_width);
}

TEST_CASE("Line height rounds fractional metrics up and preserves whole pixels")
{
    SkFontMetrics metrics{};
    metrics.fAscent = -11.5f;
    metrics.fDescent = 2.5f;
    REQUIRE(line_height_of(metrics) == 14);

    metrics.fDescent = 2.75f;
    REQUIRE(line_height_of(metrics) == 15);
}

TEST_CASE("Text lines are ascent plus descent rounded up to whole pixels")
{
    circle::runtime host;
    circle::scene view{200, 100};
    auto one = view.content_item()->add<circle::text>();
    auto three = view.content_item()->add<circle::text>();
    for (auto* label : {one.get(), three.get()})
    {
        label->font.family = "Roboto";
        label->font.pixel_size = 14;
    }
    one->text = "x";
    three->text = "a\nb\nc";

    auto font = make_sk_font(one->font);
    REQUIRE(font);
    SkFontMetrics metrics;
    font->getMetrics(&metrics);
    const float line = std::ceil(metrics.fDescent - metrics.fAscent);

    // QQuickText stacks QTextLine::height(), which rounds each line up.
    REQUIRE(*one->implicit_height == line);
    REQUIRE(*three->implicit_height == 3 * line);
}

TEST_CASE("Text edit lines are ascent plus descent rounded up to whole pixels")
{
    circle::runtime host;
    circle::scene view{200, 200};
    auto edit = view.content_item()->add<circle::text_edit>();
    edit->font.family = "Roboto";
    edit->font.pixel_size = 14;

    auto font = make_sk_font(edit->font);
    REQUIRE(font);
    SkFontMetrics metrics;
    font->getMetrics(&metrics);
    const float line = std::ceil(metrics.fDescent - metrics.fAscent);

    // QQuickTextEdit stacks QTextLine::height() like Text: 1, 2 and 5 lines
    // of Noto Sans 14 px are 20, 40 and 100 px high.
    edit->text = "x";
    REQUIRE(*edit->content_height == line);
    REQUIRE(*edit->implicit_height == line);
    REQUIRE(edit->cursor_rectangle->height == line);
    edit->text = "a\nb";
    REQUIRE(*edit->implicit_height == 2 * line);
    edit->text = "a\nb\nc\nd\ne";
    REQUIRE(*edit->content_height == 5 * line);
    REQUIRE(edit->position_to_rectangle(8).y == 4 * line);
    edit->text = "";
    REQUIRE(*edit->implicit_height == line);
}

TEST_CASE("Text input line is ascent plus descent rounded up to whole pixels")
{
    circle::runtime host;
    circle::scene view{200, 100};
    auto input = view.content_item()->add<circle::text_input>();
    input->font.family = "Roboto";
    input->font.pixel_size = 14;
    input->text = "x";

    auto font = make_sk_font(input->font);
    REQUIRE(font);
    SkFontMetrics metrics;
    font->getMetrics(&metrics);
    const float line = std::ceil(metrics.fDescent - metrics.fAscent);

    // QQuickTextInput is one QTextLine high: Noto Sans 14 px gives 20 px.
    REQUIRE(*input->content_height == line);
    REQUIRE(*input->implicit_height == line);
    REQUIRE(input->cursor_rectangle->height == line);
}

TEST_CASE("Control label lines are ascent plus descent rounded up")
{
    circle::runtime host;
    circle::font descriptor;
    descriptor.pixel_size = 14;
    auto font = make_sk_font(descriptor);
    REQUIRE(font);
    SkFontMetrics metrics;
    font->getMetrics(&metrics);
    const float line = std::ceil(metrics.fDescent - metrics.fAscent);

    // A Qt Quick Controls label is a Text: three lines of Noto Sans 14 px
    // are 60 px, so a Fusion Button with them is 20 + 20 px taller.
    REQUIRE(measure_text_height("a\nb\nc", 14) == 3 * line);
    REQUIRE(extra_label_lines_height("a\nb\nc", 14) == 2 * line);
}
