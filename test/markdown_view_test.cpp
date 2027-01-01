#include <circle/accessibility.hpp>
#include <circle/event.hpp>
#include <circle/experimental/markdown_view.hpp>
#include <circle/platform_services.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/theme.hpp>

#include <catch2/catch.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using namespace circle;
using circle::experimental::markdown_view;

namespace {

struct fixture
{
    runtime host;
    scene view{host, 400, 300};
    tracking_ptr<markdown_view> document =
        view.content_item()->add<markdown_view>();

    explicit fixture(const std::string& source,
                     const platform_services& services = {})
    {
        view.set_platform_services(services);
        document->width = 400;
        document->text = source;
    }

    void pointer(pointer_event_type type, point position, int clicks = 1,
                 key_modifiers modifiers = key_modifiers::none)
    {
        const bool moves = type == pointer_event_type::move;
        held = type == pointer_event_type::press || (held && moves);
        pointer_event value;
        value.type = type;
        value.position = position;
        value.click_count = clicks;
        value.modifiers = modifiers;
        value.button = moves ? mouse_button::none : mouse_button::left;
        value.buttons = held ? mouse_buttons::left : mouse_buttons::none;
        view.send_pointer_event(value);
    }

    void drag(point from, point to)
    {
        pointer(pointer_event_type::press, from);
        pointer(pointer_event_type::move, {(from.x + to.x) / 2, to.y});
        pointer(pointer_event_type::move, to);
        pointer(pointer_event_type::release, to);
    }

    void click(point at, int clicks = 1,
               key_modifiers modifiers = key_modifiers::none)
    {
        pointer(pointer_event_type::press, at, clicks, modifiers);
        pointer(pointer_event_type::release, at, clicks, modifiers);
    }

    bool key(key_code code, key_modifiers modifiers)
    {
        key_event value;
        value.type = key_event_type::press;
        value.key = code;
        value.modifiers = modifiers;
        view.send_key_event(value);
        return value.accepted;
    }

    // In the middle of the line, in front of the first place of the text.
    point before(const std::string& wanted) const
    {
        const auto at = document->get_text(0, *document->length).find(wanted);
        REQUIRE(at != std::string::npos);
        for (float y = 2; y < *document->implicit_height; y += 2)
        {
            for (float x = 0; x < *document->width; ++x)
            {
                if (document->position_at(x, y) == static_cast<int>(at))
                {
                    return {x, y + 6};
                }
            }
        }
        FAIL("Nowhere: " + wanted);
        return {};
    }

    bool held{};

    std::optional<point> place_of(const std::string& link) const
    {
        for (float y = 2; y < *document->implicit_height; y += 4)
        {
            for (float x = 2; x < *document->width; x += 4)
            {
                if (document->link_at(x, y) == link)
                {
                    return point{x, y};
                }
            }
        }
        return {};
    }
};

} // namespace

TEST_CASE("A markdown_view wraps at its width", "[markdown]")
{
    fixture test{"Some words that need more than one line in a narrow view."};
    auto& document = *test.document;
    document.width = 2000;
    const auto single = *document.implicit_height;
    const auto natural = *document.implicit_width;
    CHECK(single > 0);
    CHECK(natural > 200);
    document.width = natural * 0.7f;
    CHECK(*document.implicit_height == 2 * single);
    CHECK(*document.implicit_width == natural);
    document.width = natural;
    CHECK(*document.implicit_height == single);
    document.text = "";
    CHECK(*document.implicit_height == 0);
}

TEST_CASE("A markdown_view follows its implicit width", "[markdown]")
{
    runtime host;
    scene view{host, 400, 300};
    const auto document = view.content_item()->add<markdown_view>();
    document->text = "One line with `code`, **bold** and [a link](x).";
    CHECK(*document->width == *document->implicit_width);
    const auto line = *document->implicit_height;
    document->width = 2000;
    CHECK(*document->implicit_height == line);
}

TEST_CASE("The font of a markdown_view scales the document", "[markdown]")
{
    fixture test{"# Title\n\nText with `code`\n\n- item"};
    const auto height = *test.document->implicit_height;
    test.document->font.pixel_size = 28;
    CHECK(*test.document->implicit_height > 1.7f * height);

    fixture themed{"Text"};
    const auto before = *themed.document->implicit_height;
    auto larger = light_theme();
    larger.control_font_size = 28;
    themed.view.theme = larger;
    CHECK(*themed.document->implicit_height > 1.7f * before);
}

TEST_CASE("Headings of a markdown_view have anchors and places", "[markdown]")
{
    fixture test{"# First\n\ntext\n\n## Same\n\n> ## Same\n"};
    const auto headings = test.document->headings();
    REQUIRE(headings.size() == 3);
    CHECK(headings[0].text == "First");
    CHECK(headings[0].level == 1);
    CHECK(headings[0].y == 0);
    CHECK(headings[1].anchor == "same");
    CHECK(headings[2].anchor == "same-1");
    CHECK(headings[1].y < headings[2].y);
    CHECK(test.document->anchor_position("same") == headings[1].y);
    CHECK_FALSE(test.document->anchor_position("missing"));
}

TEST_CASE("Links of a markdown_view react to the pointer", "[markdown]")
{
    fixture test{"Go to [here](first) or\n\n| a |\n|---|\n| [there](second) |"};
    std::vector<std::string> activated;
    std::vector<std::string> hovered;
    test.document->link_activated +=
        [&](const std::string& link) { activated.push_back(link); };
    test.document->link_hovered +=
        [&](const std::string& link) { hovered.push_back(link); };
    for (const std::string link : {"first", "second"})
    {
        const auto place = test.place_of(link);
        REQUIRE(place);
        test.pointer(pointer_event_type::move, *place);
        CHECK(*test.document->hovered_link == link);
        CHECK(*test.document->cursor_shape ==
              cursor_shape::pointing_hand_cursor);
        test.pointer(pointer_event_type::press, *place);
        test.pointer(pointer_event_type::release, *place);
    }
    CHECK(activated == std::vector<std::string>{"first", "second"});
    test.pointer(pointer_event_type::move, {399, 299});
    CHECK(test.document->hovered_link->empty());
    CHECK(*test.document->cursor_shape == cursor_shape::i_beam_cursor);
    CHECK(hovered == std::vector<std::string>{"first", "second", ""});
    test.pointer(pointer_event_type::press, {2, 2});
    test.pointer(pointer_event_type::release, {2, 2});
    CHECK(activated.size() == 2);
}

TEST_CASE("A link of a markdown_view may replace the document", "[markdown]")
{
    fixture test{"[next](other)"};
    test.document->link_activated +=
        [&](const std::string&) { test.document->text = "done"; };
    const auto place = test.place_of("other");
    REQUIRE(place);
    test.pointer(pointer_event_type::move, *place);
    test.pointer(pointer_event_type::press, *place);
    test.pointer(pointer_event_type::release, *place);
    CHECK(*test.document->text == "done");
    CHECK(test.document->hovered_link->empty());
    CHECK(*test.document->cursor_shape == cursor_shape::i_beam_cursor);
}

TEST_CASE("A markdown_view may be destroyed by its link", "[markdown]")
{
    runtime host;
    scene view{host, 400, 300};
    auto document = make_ptr<markdown_view>();
    view.content_item()->add(document);
    document->width = 400;
    document->text = "[close](x)";
    document->link_activated += [&](const std::string&) { document.reset(); };
    pointer_event value;
    value.position = {8, 10};
    value.button = mouse_button::left;
    value.type = pointer_event_type::press;
    value.buttons = mouse_buttons::left;
    view.send_pointer_event(value);
    value.type = pointer_event_type::release;
    value.buttons = mouse_buttons::none;
    view.send_pointer_event(value);
    CHECK_FALSE(document);
}

TEST_CASE("A markdown_view paints its text, boxes and theme", "[markdown]")
{
    fixture test{"text\n\n```\ncode\n```\n"};
    const auto pixel = [&](unsigned x, unsigned y) {
        raster_target target{400, 300};
        test.view.render(target);
        const auto* at = static_cast<const std::uint8_t*>(target.pixels()) +
                         y * target.row_bytes() + x * 4;
        return at[0] + at[1] + at[2];
    };
    const auto bottom = static_cast<unsigned>(*test.document->implicit_height);
    const int background = pixel(390, bottom + 20);
    const int code = pixel(390, bottom - 8);
    CHECK(code < background);
    test.view.theme = dark_theme();
    CHECK(pixel(390, bottom + 20) < 200);
    CHECK(pixel(390, bottom - 8) > pixel(390, bottom + 20));
}

TEST_CASE("Blocks of a markdown_view are in the accessibility tree",
          "[markdown]")
{
    fixture test{"# Title\n\n- one **two**\n- three\n\n***\n\nend"};
    std::vector<accessible_node> nodes;
    collect_accessible(*test.document, nodes);
    REQUIRE(nodes.size() == 1);
    CHECK(nodes[0].role == accessible_role::grouping);
    const auto& blocks = nodes[0].children;
    REQUIRE(blocks.size() == 3);
    CHECK(blocks[0].name == "Title");
    CHECK(blocks[1].name == "one two\nthree");
    CHECK(blocks[2].name == "end");
    CHECK(blocks[0].bounds.y < blocks[1].bounds.y);
}

TEST_CASE("The text of a markdown_view has no formatting", "[markdown]")
{
    fixture test{"# Title\n\nPara **bold** [link](x)\nend\n\n- one\n  1. sub\n"
                 "- [x] two\n\n```\na\n\n\tb\n```\n\n| a | b |\n|---|---|\n"
                 "| c | `d` |\n\n***\n\n> quote"};
    test.document->select_all();
    const std::string expected = "Title\nPara bold link end\none\nsub\ntwo\n"
                                 "a\n\n\tb\na\tb\nc\td\nquote";
    CHECK(*test.document->selected_text == expected);
    CHECK(*test.document->length == static_cast<int>(expected.size()));
    CHECK(*test.document->selection_start == 0);
    CHECK(*test.document->selection_end == *test.document->length);
    test.document->deselect();
    CHECK(test.document->selected_text->empty());
}

TEST_CASE("Code of a markdown_view keeps its tabs", "[markdown]")
{
    fixture test{"```\nall:\n\tcc -o\ta b\n```"};
    CHECK(test.document->get_text(0, 100) == "all:\n\tcc -o\ta b");
    // The tab is as wide as four letters of the line above.
    const auto code = test.before("c -");
    const auto all = test.before("ll");
    fixture letters{"```\nabcdXY\n```"};
    CHECK(code.x - all.x ==
          Approx(letters.before("Y").x - letters.before("b").x).margin(1));
}

TEST_CASE("Positions of a markdown_view count UTF-16 units", "[markdown]")
{
    fixture test{"ż😀**b**"};
    CHECK(*test.document->length == 4);
    test.document->select(3, 1);
    CHECK(*test.document->selected_text == "😀");
    CHECK(*test.document->selection_start == 1);
    CHECK(*test.document->selection_end == 3);
    test.document->select(0, 5);
    CHECK(*test.document->selected_text == "😀");
}

TEST_CASE("Dragging selects text across the blocks of a markdown_view",
          "[markdown]")
{
    fixture test{"# Title\n\nFirst **bold** text\n\n- item `code` end"};
    test.drag(test.before("bold"), test.before("end"));
    CHECK(*test.document->selected_text == "bold text\nitem code ");
    test.drag(test.before("code"), test.before("First"));
    CHECK(*test.document->selected_text == "First bold text\nitem ");
    test.click(test.before("end"), 1, key_modifiers::shift);
    CHECK(*test.document->selected_text == "code ");
    test.click(test.before("bold"));
    CHECK(test.document->selected_text->empty());
    // Places beside the text belong to the nearest line.
    test.drag({0, 0}, {399, 299});
    CHECK(*test.document->selected_text == test.document->get_text(0, 100));
    test.document->select_by_mouse = false;
    test.document->deselect();
    test.drag(test.before("bold"), test.before("end"));
    CHECK(test.document->selected_text->empty());
}

TEST_CASE("Clicks select words and lines of a markdown_view", "[markdown]")
{
    fixture test{"one two three\n\n| cell a | cell b |\n|---|---|\n| c | d |"};
    auto at = test.before("wo th");
    test.click(at, 2);
    CHECK(*test.document->selected_text == "two");
    test.pointer(pointer_event_type::press, at, 2);
    test.pointer(pointer_event_type::move, test.before("hree"));
    CHECK(*test.document->selected_text == "two three");
    test.pointer(pointer_event_type::move, test.before("ne"));
    CHECK(*test.document->selected_text == "one two");
    test.pointer(pointer_event_type::release, test.before("ne"));
    test.click(at, 3);
    CHECK(*test.document->selected_text == "one two three");
    test.click(test.before("b\n"), 3);
    CHECK(*test.document->selected_text == "cell b");
}

TEST_CASE("A cell of a markdown_view table covers its whole row", "[markdown]")
{
    fixture test{"| a | b |\n|---|---|\n| short | many words that wrap to "
                 "several lines because the view is narrow |"};
    test.document->width = 160;
    const auto cell = test.before("short");
    const int position = test.document->position_at(cell.x, cell.y);
    CHECK(test.document->position_at(cell.x, cell.y + 60) == position);
}

TEST_CASE("Keys and the clipboard of a markdown_view", "[markdown]")
{
    std::string clipboard;
    platform_services services;
    services.write_clipboard = [&](std::string_view value) {
        clipboard = value;
    };
    fixture test{"Some **words** here", services};
    const auto control = key_modifiers::control;
    test.key(key_code::a, control);
    CHECK(test.document->selected_text->empty());
    test.click(test.before("words"));
    CHECK(*test.document->active_focus);
    CHECK(test.key(key_code::c, control));
    CHECK(clipboard.empty());
    CHECK(test.key(key_code::a, control));
    CHECK(test.key(key_code::c, control));
    CHECK(clipboard == "Some words here");

    const auto other = test.view.content_item()->add<item>();
    other->force_active_focus();
    CHECK(test.document->selected_text->empty());
    test.document->persistent_selection = true;
    test.document->force_active_focus();
    test.document->select(0, 4);
    other->force_active_focus();
    CHECK(*test.document->selected_text == "Some");
}

TEST_CASE("Selecting over a link of a markdown_view does not open it",
          "[markdown]")
{
    fixture test{"Go to [the other page](x) now"};
    int activated = 0;
    test.document->link_activated += [&] { ++activated; };
    const auto at = test.before("other");
    test.drag(at, {at.x + 8, at.y});
    CHECK_FALSE(test.document->selected_text->empty());
    CHECK(activated == 0);
    test.click(at);
    CHECK(activated == 1);
}

TEST_CASE("The context menu of a markdown_view keeps the selection",
          "[markdown]")
{
    fixture test{"Some words here"};
    test.document->select(0, 10);
    auto at = test.before("words");
    pointer_event value;
    value.type = pointer_event_type::press;
    value.position = at;
    value.button = mouse_button::right;
    value.buttons = mouse_buttons::right;
    test.view.send_pointer_event(value);
    CHECK_FALSE(test.view.overlay()->children().empty());
    CHECK(*test.document->selected_text == "Some words");
}

TEST_CASE("A new document clears the selection of a markdown_view",
          "[markdown]")
{
    fixture test{"Some words here"};
    test.document->select(5, 10);
    test.document->font.pixel_size = 20;
    CHECK(*test.document->selected_text == "words");
    test.document->text = "x";
    CHECK(test.document->selected_text->empty());
    CHECK(*test.document->length == 1);
}

TEST_CASE("A finger on a markdown_view scrolls and selects when held",
          "[markdown]")
{
    fixture test{"Some words here"};
    pointer_event value;
    value.type = pointer_event_type::press;
    value.device = pointer_device_type::touch;
    value.position = test.before("ords");
    value.button = mouse_button::left;
    value.buttons = mouse_buttons::left;
    test.view.send_pointer_event(value);
    CHECK(test.document->selected_text->empty());
    test.host.advance(std::chrono::milliseconds{1000});
    CHECK(*test.document->selected_text == "words");
}

TEST_CASE("A markdown_view paints its selection behind the text", "[markdown]")
{
    fixture test{"word\n\nother"};
    test.document->selection_color = color{0xff0000};
    const auto red = [&](point at) {
        raster_target target{400, 300};
        test.view.render(target);
        const auto* pixel = static_cast<const std::uint8_t*>(target.pixels()) +
                            static_cast<unsigned>(at.y) * target.row_bytes() +
                            static_cast<unsigned>(at.x) * 4;
        return pixel[0] > 200 && pixel[1] < 60 && pixel[2] < 60;
    };
    const point corner{1, 1};
    CHECK_FALSE(red(corner));
    test.document->select(0, 4);
    CHECK(red(corner));
    CHECK_FALSE(red({1, test.before("other").y}));
}
