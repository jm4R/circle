#include "private/text_layout.hpp"
#include "private/text_shaping.hpp"

#include <circle/controls/button.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/menu.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>

#include <catch2/catch.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

using namespace circle;

namespace {

SkFont test_font()
{
    circle::font value;
    value.pixel_size = 16;
    auto result = detail::make_sk_font(value);
    REQUIRE(result);
    return *result;
}

const std::string sentence = "The quick brown fox jumps over the lazy dog";
const std::string paragraphs =
    "The quick brown fox\njumps over the lazy dog and then some";

ptr<text> make_text(const std::string& value, text::elide_mode_t mode)
{
    auto result = make_ptr<text>();
    result->font.pixel_size = 16;
    result->text = value;
    result->elide = mode;
    return result;
}

// First and last column with dark ink in the given rows.
std::pair<int, int> ink_columns(const raster_target& target, int width, int top,
                                int bottom, int skip = 0)
{
    int first = -1, last = -1;
    for (int y = top; y < bottom; ++y)
    {
        const auto* row = static_cast<const std::uint8_t*>(target.pixels()) +
                          y * target.row_bytes();
        for (int x = skip; x < width - skip; ++x)
        {
            const auto* p = row + x * 4;
            if (p[0] + p[1] + p[2] < 450)
            {
                first = first < 0 ? x : std::min(first, x);
                last = std::max(last, x);
            }
        }
    }
    return {first, last};
}

} // namespace

TEST_CASE("Elided text keeps the requested part within the width")
{
    runtime host_runtime;
    const auto font = test_font();
    const auto width_of = [&](const std::string& value) {
        return detail::shape_line(value, font, false).width;
    };
    const auto ellipsis = detail::ellipsis_for(font);

    const auto right =
        detail::elide_text(sentence, font, 120, detail::text_elide::right);
    CHECK(right.text == sentence.substr(0, right.prefix) + ellipsis);
    CHECK(right.prefix > 0);
    CHECK(width_of(right.text) <= 120.5f);
    CHECK(width_of(sentence.substr(0, right.prefix + 1) + ellipsis) > 119);

    const auto left =
        detail::elide_text(sentence, font, 120, detail::text_elide::left);
    CHECK(left.text.starts_with(ellipsis));
    CHECK(sentence.ends_with(left.text.substr(ellipsis.size())));
    CHECK(width_of(left.text) <= 120.5f);

    const auto middle =
        detail::elide_text(sentence, font, 120, detail::text_elide::middle);
    const auto kept_end = middle.text.substr(middle.prefix + ellipsis.size());
    CHECK(middle.text.starts_with("The"));
    CHECK(sentence.ends_with(kept_end));
    CHECK(kept_end.size() == middle.prefix);

    const auto whole =
        detail::elide_text("fits", font, 200, detail::text_elide::right);
    CHECK(whole.text == "fits");
    CHECK(whole.prefix == 4);
    CHECK(detail::elide_text(sentence, font, 3, detail::text_elide::right)
              .text.empty());
}

TEST_CASE("Elision never splits a grapheme cluster")
{
    if (!detail::text_shaping_available())
    {
        return;
    }
    runtime host_runtime;
    const auto font = test_font();
    const std::string cluster = "e\xcc\x81";
    std::string accents;
    for (int index = 0; index < 20; ++index)
    {
        accents += cluster;
    }
    for (float width = 20; width < 100; width += 3)
    {
        const auto result =
            detail::elide_text(accents, font, width, detail::text_elide::right);
        CHECK(result.prefix % cluster.size() == 0);
    }
}

TEST_CASE("A cut Arabic word keeps its joined letter shape")
{
    if (!detail::text_shaping_available())
    {
        return;
    }
    runtime host_runtime;
    const auto font = test_font();
    const std::string word = "سسسسسسسسسسسسسسسسسسسس";
    const auto result =
        detail::elide_text(word, font, 80, detail::text_elide::right);
    REQUIRE(result.prefix > 0);
    CHECK(result.text.substr(result.prefix).starts_with("\xe2\x80\x8d"));
}

TEST_CASE("Text without an assigned width is never elided")
{
    runtime host_runtime;
    for (const auto mode :
         {text::elide_left, text::elide_middle, text::elide_right})
    {
        auto label = make_text(sentence, mode);
        CHECK_FALSE(*label->truncated);
        CHECK(*label->line_count == 1);
        const auto width = *label->width;
        label->text = sentence + sentence;
        CHECK_FALSE(*label->truncated);
        CHECK(*label->width > width);
        label->text = paragraphs;
        CHECK_FALSE(*label->truncated);
        CHECK(*label->line_count == 2);
        label->text = "";
        CHECK_FALSE(*label->truncated);
        CHECK(*label->line_count == 1);
    }
}

TEST_CASE("Wrapped text without an assigned width follows a longer text")
{
    runtime host_runtime;
    auto label = make_text("one two", text::elide_none);
    label->wrap_mode = text::word_wrap;
    label->text = sentence;
    CHECK(*label->line_count == 1);
    CHECK(*label->width == *label->implicit_width);
}

TEST_CASE("Eliding a single line keeps the implicit size")
{
    runtime host_runtime;
    for (const auto mode :
         {text::elide_left, text::elide_middle, text::elide_right})
    {
        auto label = make_text(sentence, mode);
        const auto natural = *label->implicit_width;
        const auto line = *label->implicit_height;
        label->width = 100;
        CHECK(*label->truncated);
        CHECK(*label->implicit_width == natural);
        CHECK(*label->implicit_height == line);
        CHECK(*label->line_count == 1);
        label->width = natural;
        CHECK_FALSE(*label->truncated);
        label->width = 0;
        CHECK(*label->truncated);
        CHECK(*label->line_count == 0);
        label->width = 100;
        label->elide = text::elide_none;
        CHECK_FALSE(*label->truncated);
        CHECK(*label->line_count == 1);
    }
}

TEST_CASE("Only right elision ends text at the height or the line limit")
{
    runtime host_runtime;
    auto label = make_text(sentence, text::elide_right);
    const auto line = *label->implicit_height;
    label->width = 100;
    label->wrap_mode = text::word_wrap;
    const int all = *label->line_count;
    const auto natural = *label->implicit_width;
    REQUIRE(all > 2);
    CHECK_FALSE(*label->truncated);

    label->height = line * 2 + 5;
    CHECK(*label->line_count == 2);
    CHECK(*label->truncated);
    CHECK(*label->implicit_height == line * all);
    CHECK(*label->implicit_width == natural);
    label->height = line * 2 - 1;
    CHECK(*label->line_count == 1);
    label->height = 5;
    CHECK(*label->line_count == 1);
    label->height = line * all;
    CHECK_FALSE(*label->truncated);

    label->height = line * 2 + 5;
    label->elide = text::elide_middle;
    CHECK(*label->line_count == all);
    CHECK_FALSE(*label->truncated);

    label->maximum_line_count = 2;
    CHECK(*label->line_count == 2);
    CHECK(*label->truncated);
    CHECK(*label->implicit_height == line * 2);
    label->elide = text::elide_none;
    CHECK(*label->truncated);
}

TEST_CASE("Several lines without a height limit are not elided")
{
    runtime host_runtime;
    auto label = make_text(paragraphs, text::elide_right);
    label->width = 100;
    CHECK(*label->line_count == 2);
    CHECK_FALSE(*label->truncated);
}

TEST_CASE("Elided text is painted inside its width")
{
    runtime host_runtime;
    scene view{400, 200};
    raster_target target{400, 200};
    auto label = view.content_item()->add<text>();
    label->font.pixel_size = 16;
    label->x = 100;
    label->width = 100;
    label->text = sentence;
    const auto columns = [&](int top, int bottom) {
        REQUIRE(view.render(target) == render_result::rendered);
        return ink_columns(target, 400, top, bottom);
    };
    CHECK(columns(0, 25).second > 250);
    for (const auto mode :
         {text::elide_left, text::elide_middle, text::elide_right})
    {
        label->elide = mode;
        const auto [first, last] = columns(0, 25);
        CHECK(first >= 99);
        CHECK(first < 110);
        CHECK(last > 170);
        CHECK(last <= 201);
    }

    // A complete paragraph whose followers are left out gets an ellipsis.
    label->text = "a\nb";
    label->maximum_line_count = 1;
    const auto marked = columns(0, 25);
    label->elide = text::elide_none;
    CHECK(marked.second > columns(0, 25).second + 5);
}

TEST_CASE("Control labels end with an ellipsis when too long")
{
    runtime host_runtime;
    scene view{400, 300};
    raster_target target{400, 300};
    const auto last_ink = [&] {
        REQUIRE(view.render(target) == render_result::rendered);
        return ink_columns(target, 400, 10, 30, 0).second;
    };
    const auto palette = *view.theme;

    SECTION("group_box title")
    {
        auto box = view.content_item()->add<group_box>();
        box->width = 120;
        box->height = 100;
        box->title = sentence;
        CHECK(last_ink() <= 120);
    }
    SECTION("check_box")
    {
        auto box = view.content_item()->add<check_box>();
        box->height = 40;
        box->text = sentence;
        CHECK(last_ink() > 200);
        box->width = 120;
        CHECK(last_ink() <= 120);
    }
    SECTION("button")
    {
        auto action = view.content_item()->add<button>();
        action->height = 40;
        action->text = sentence;
        CHECK(last_ink() > 200);
        action->width = 120;
        CHECK(last_ink() <= 120);
    }
    SECTION("menu_item keeps its shortcut readable")
    {
        auto row = view.content_item()->add<menu_item>();
        row->height = 40;
        row->text = "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMM";
        row->shortcut = "Ctrl+X";
        row->width = 200;
        REQUIRE(view.render(target) == render_result::rendered);
        const auto shortcut_start = 200 - int(palette.horizontal_padding) - 60;
        // The gap before the shortcut stays free of the label.
        const auto gap = ink_columns(target, shortcut_start, 10, 30).second;
        CHECK(gap < shortcut_start);
        CHECK(ink_columns(target, 400, 10, 30).second <= 200);
    }
}

TEST_CASE("dialog elides a long title")
{
    runtime host_runtime;
    dialog window;
    auto* header = dynamic_cast<label*>((*window.header).get());
    REQUIRE(header);
    CHECK(*header->elide == text::elide_right);
}
