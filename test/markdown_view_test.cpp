#include <circle/accessibility.hpp>
#include <circle/event.hpp>
#include <circle/experimental/markdown_view.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text.hpp>
#include <circle/theme.hpp>

#include <catch2/catch.hpp>

#include <cstdint>
#include <optional>
#include <string>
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

    explicit fixture(const std::string& source)
    {
        document->width = 400;
        document->text = source;
    }

    void pointer(pointer_event_type type, point position)
    {
        pointer_event value;
        value.type = type;
        value.position = position;
        value.button = type == pointer_event_type::move ? mouse_button::none
                                                        : mouse_button::left;
        value.buttons = type == pointer_event_type::press ? mouse_buttons::left
                                                          : mouse_buttons::none;
        view.send_pointer_event(value);
    }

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
    CHECK(*test.document->cursor_shape == cursor_shape::arrow_cursor);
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
    CHECK(*test.document->cursor_shape == cursor_shape::arrow_cursor);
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
