#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/text_edit.hpp>
#include <circle/text_input.hpp>

#include <catch2/catch.hpp>

#include <limits>
#include <numeric>
#include <string>

using namespace circle;
using namespace circle::detail;

namespace {

SkFont test_font()
{
    circle::font value;
    value.pixel_size = 16;
    auto result = make_sk_font(value);
    REQUIRE(result);
    return *result;
}

bool flagged(const std::vector<std::uint8_t>& flags, std::size_t offset,
             std::uint8_t flag)
{
    return (flags[offset] & flag) != 0;
}

} // namespace

TEST_CASE("Shaped lines agree with logical advances for Latin text")
{
    runtime host_runtime;
    const auto font = test_font();
    const std::string value = "Shaping office";
    const auto line = shape_line(value, font, false);
    REQUIRE(line.blob);
    REQUIRE(line.carets.size() == value.size() + 1);
    REQUIRE(line.carets.front() == 0);
    REQUIRE(line.carets.back() == Approx(line.width));
    for (std::size_t i = 1; i < line.carets.size(); ++i)
    {
        REQUIRE(line.carets[i] >= line.carets[i - 1]);
    }
    const auto advances = code_point_advances(value, font);
    REQUIRE(std::accumulate(advances.begin(), advances.end(), 0.0f) ==
            Approx(line.width).margin(0.01));
    REQUIRE(shape_line({}, font, false).carets == std::vector<float>{0.0f});
}

TEST_CASE("Paragraph direction follows the first strong character")
{
    REQUIRE_FALSE(is_right_to_left("123 hello"));
    REQUIRE(is_right_to_left("12 שלום world"));
    REQUIRE(is_right_to_left("«مرحبا»"));
    REQUIRE_FALSE(is_right_to_left("— zażółć"));
    REQUIRE_FALSE(is_right_to_left(""));
}

TEST_CASE("Right-to-left runs place carets from the right")
{
    runtime host_runtime;
    if (!text_shaping_available())
    {
        SUCCEED("bidirectional shaping is not built in");
        return;
    }
    const auto font = test_font();
    const std::string hebrew = "שלום";
    const auto line = shape_line(hebrew, font, true);
    REQUIRE(line.carets.size() == 5);
    REQUIRE(line.carets.front() == Approx(line.width));
    REQUIRE(line.carets.back() == Approx(0.0f));
    for (std::size_t i = 1; i < line.carets.size(); ++i)
    {
        REQUIRE(line.carets[i] <= line.carets[i - 1]);
    }

    const std::string mixed = "ab שלום";
    const auto mixed_line = shape_line(mixed, font, false);
    REQUIRE(mixed_line.carets[0] == Approx(0.0f));
    REQUIRE(mixed_line.carets[1] > mixed_line.carets[0]);
    // The Hebrew word is reversed: its first letter sits at its right edge.
    REQUIRE(mixed_line.carets[3] > mixed_line.carets[6]);
}

TEST_CASE("Labels are shaped once per text and font")
{
    runtime host_runtime;
    const auto font = test_font();
    auto larger = font;
    larger.setSize(font.getSize() * 2);

    const auto label = shape_label("Label", font);
    REQUIRE(label->blob);
    REQUIRE(label->width == Approx(shape_line("Label", font, false).width));
    REQUIRE(shape_label("Label", font) == label);
    REQUIRE(shape_label("Label", larger)->width > label->width);
    REQUIRE(shape_label("Longer label", font)->width > label->width);
    REQUIRE_FALSE(shape_label("", font)->blob);

    const std::string hebrew = "שלום";
    REQUIRE(shape_label(hebrew, font)->carets ==
            shape_line(hebrew, font, true).carets);
}

TEST_CASE("Segmentation finds graphemes and line break opportunities")
{
    runtime host_runtime;
    const std::string accented = "e\xcc\x81x";
    auto flags = segment_text(accented);
    REQUIRE(flagged(flags, 0, grapheme_start));
    REQUIRE_FALSE(flagged(flags, 1, grapheme_start));
    REQUIRE(flagged(flags, 3, grapheme_start));

    const std::string technologist =
        "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb!";
    flags = segment_text(technologist);
    for (std::size_t offset = 1; offset < 11; ++offset)
    {
        REQUIRE_FALSE(flagged(flags, offset, grapheme_start));
    }
    REQUIRE(flagged(flags, 11, grapheme_start));

    const std::string flags_text =
        "\xf0\x9f\x87\xb5\xf0\x9f\x87\xb1\xf0\x9f\x87\xa9\xf0\x9f\x87\xaa";
    flags = segment_text(flags_text);
    REQUIRE(flagged(flags, 0, grapheme_start));
    REQUIRE_FALSE(flagged(flags, 4, grapheme_start));
    REQUIRE(flagged(flags, 8, grapheme_start));

    const std::string words = "hello world";
    flags = segment_text(words);
    REQUIRE(flagged(flags, 6, break_opportunity));
    REQUIRE_FALSE(flagged(flags, 3, break_opportunity));
    REQUIRE(flagged(flags, 5, whitespace));

    const std::string japanese = "日本語";
    flags = segment_text(japanese);
    REQUIRE(flagged(flags, 3, break_opportunity));
    REQUIRE(flagged(flags, 6, break_opportunity));
}

TEST_CASE("The ASCII segmentation fast path matches ICU exactly")
{
    runtime host_runtime;
    if (!text_shaping_available())
    {
        SUCCEED("ICU segmentation is not built in");
        return;
    }
    const std::string alphabet = "aZ09 .,;:!?'\"";
    std::uint32_t state = 12345;
    const auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    for (int sample = 0; sample < 4000; ++sample)
    {
        std::string value;
        const auto length = 1 + next() % 12;
        for (std::uint32_t i = 0; i < length; ++i)
        {
            value.push_back(alphabet[next() % alphabet.size()]);
        }
        INFO("text: [" << value << "]");
        REQUIRE(segment_text(value) == segment_text_with_unicode(value));
    }
}

TEST_CASE("Editors move and delete by grapheme clusters")
{
    runtime host_runtime;
    scene view{400, 200};
    auto editor = view.content_item()->add<text_edit>();
    editor->width = 300;
    editor->height = 100;
    // "e" + combining acute, a woman technologist ZWJ sequence, then "x".
    const std::string accented = "e\xcc\x81";
    const std::string technologist =
        "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb";
    editor->text = accented + technologist + "x";
    editor->force_active_focus();
    editor->cursor_position = 0;
    const auto press = [&](key_code key) {
        key_event ev{key};
        view.send_key_event(ev);
    };

    press(key_code::right);
    REQUIRE(*editor->cursor_position == 2);
    press(key_code::right);
    REQUIRE(*editor->cursor_position == 7);
    press(key_code::left);
    REQUIRE(*editor->cursor_position == 2);

    press(key_code::delete_key);
    REQUIRE(*editor->text == accented + "x");
    press(key_code::backspace);
    REQUIRE(*editor->text == "ex");
    REQUIRE(*editor->cursor_position == 1);
}

TEST_CASE("Hit testing and password masks use grapheme clusters")
{
    runtime host_runtime;
    const auto font = test_font();
    text_layout layout;
    const std::string accented = "e\xcc\x81"
                                 "e\xcc\x81"
                                 "e\xcc\x81";
    layout.layout(accented, font, text_wrap::none,
                  std::numeric_limits<float>::infinity(), 0);
    for (float x = 0; x < 60; x += 0.5f)
    {
        const auto byte = layout.byte_at(0, x);
        REQUIRE(byte % 3 == 0);
    }

    scene view{400, 100};
    auto secret = view.content_item()->add<text_input>();
    secret->echo_mode = text_input::password;
    secret->text = "a\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb";
    REQUIRE(*secret->display_text == "\xe2\x80\xa2\xe2\x80\xa2");
    const auto end = secret->position_to_rectangle(*secret->length);
    REQUIRE(secret->position_at(end.x + 1, 5) == *secret->length);
}

TEST_CASE("Left alignment follows the text direction unless disabled")
{
    runtime host_runtime;
    trackable<text> label;
    label->width = 300;
    label->text = "שלום";
    REQUIRE(*label->effective_horizontal_alignment == text::align_right);
    label->text = "hello";
    REQUIRE(*label->effective_horizontal_alignment == text::align_left);
    label->text = "שלום";
    label->horizontal_alignment = text::align_hcenter;
    REQUIRE(*label->effective_horizontal_alignment == text::align_hcenter);
    label->horizontal_alignment = text::align_right;
    REQUIRE(*label->effective_horizontal_alignment == text::align_right);
    label->horizontal_alignment = text::align_left;
    REQUIRE(*label->effective_horizontal_alignment == text::align_right);
    label->align_by_text_direction = false;
    REQUIRE(*label->effective_horizontal_alignment == text::align_left);
    label->align_by_text_direction = true;
    REQUIRE(*label->effective_horizontal_alignment == text::align_right);

    trackable<text> fixed;
    fixed->align_by_text_direction = false;
    fixed->text = "שלום";
    REQUIRE(*fixed->effective_horizontal_alignment == text::align_left);

    scene view{400, 200};
    auto editor = view.content_item()->add<text_edit>();
    editor->width = 300;
    editor->height = 100;
    editor->text = "hello\nשלום";
    REQUIRE(*editor->effective_horizontal_alignment == text_edit::align_left);
    const auto latin = editor->position_to_rectangle(0);
    const auto hebrew = editor->position_to_rectangle(6);
    REQUIRE(latin.x < 10);
    // Like QQuickTextEdit, the Hebrew paragraph follows the text's left
    // alignment; its logical start is its right end.
    REQUIRE(hebrew.x < 100);

    editor->text = "שלום\nhello";
    REQUIRE(*editor->effective_horizontal_alignment == text_edit::align_right);
    REQUIRE(editor->position_to_rectangle(0).x > 250);
    REQUIRE(editor->position_to_rectangle(5).x > 200);

    auto field = view.content_item()->add<text_input>();
    field->width = 300;
    field->text = "مرحبا";
    REQUIRE(*field->effective_horizontal_alignment == text_input::align_right);
    REQUIRE(field->cursor_rectangle->x ==
            field->position_to_rectangle(*field->cursor_position).x);
    REQUIRE(field->position_to_rectangle(0).x > 250);
    field->align_by_text_direction = false;
    REQUIRE(*field->effective_horizontal_alignment == text_input::align_left);
    REQUIRE(field->position_to_rectangle(0).x < 100);
    REQUIRE(field->cursor_rectangle->x ==
            field->position_to_rectangle(*field->cursor_position).x);
}

TEST_CASE("Text direction skips the byte order mark and honours bidi marks")
{
    // Like QTextEngine's first strong character: U+FEFF and the ornate
    // parentheses are neutral, U+200E and U+200F are strong marks.
    runtime host_runtime;
    trackable<text> label;
    label->width = 300;
    const std::pair<const char*, text::horizontal_alignment_t> cases[] = {
        {"\xef\xbb\xbf"
         "1",
         text::align_left},
        {"\xef\xbb\xbf"
         "abc",
         text::align_left},
        {"\xef\xbb\xbf\xd7\xa9\xd7\x9c", text::align_right},
        {"\xe2\x80\x8f"
         "1",
         text::align_right},
        {"\xe2\x80\x8e\xd7\xa9", text::align_left},
        {"\xef\xb4\xbe"
         "1",
         text::align_left},
        {"\xef\xbb\xbc"
         "1",
         text::align_right},
    };
    for (const auto& [value, alignment] : cases)
    {
        label->text = value;
        CAPTURE(value);
        REQUIRE(*label->effective_horizontal_alignment == alignment);
    }

    scene view{400, 200};
    auto editor = view.content_item()->add<text_edit>();
    editor->width = 300;
    editor->height = 100;
    editor->text = "\xef\xbb\xbf"
                   "1\n00:00:01,000 --> 00:00:02,000";
    REQUIRE(*editor->effective_horizontal_alignment == text_edit::align_left);
    REQUIRE(editor->position_to_rectangle(0).x < 10);
}
