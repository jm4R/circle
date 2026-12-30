#include <circle/controls/scroll_area.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

#include <string>
#include <vector>

using namespace circle;

namespace {

bool press_key(scene& view, key_code key)
{
    key_event ev;
    ev.type = key_event_type::press;
    ev.key = key;
    view.send_key_event(ev);
    return ev.accepted;
}

// Counts opaque pixels of the item rendered on a transparent surface that
// lie inside the given surface rectangle.
int opaque_pixels(item& value, int left, int top, int right, int bottom)
{
    auto surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(300, 200));
    REQUIRE(surface);
    surface->getCanvas()->clear(SK_ColorTRANSPARENT);
    gfx::context context;
    context.canvas = surface->getCanvas();
    context.surface = surface.get();
    value.render(context);

    std::vector<SkColor> pixels(300 * 200);
    REQUIRE(surface->readPixels(SkImageInfo::MakeN32Premul(300, 200),
                                pixels.data(), 300 * sizeof(SkColor), 0, 0));
    int count = 0;
    for (int y = top; y < bottom; ++y)
    {
        for (int x = left; x < right; ++x)
        {
            count += SkColorGetA(pixels[y * 300 + x]) != 0;
        }
    }
    return count;
}

} // namespace

TEST_CASE("text area is a text edit with themed padding")
{
    trackable<text_area> area;
    text_edit& edit = *area;
    edit.text = "Circle";
    REQUIRE(area->length == 6);
    REQUIRE(area->wrap_mode == text_edit::no_wrap);
    REQUIRE(area->vertical_alignment == text_edit::align_top);
    REQUIRE(area->left_padding == light_theme().horizontal_padding);
    REQUIRE(area->right_padding == light_theme().horizontal_padding);
    REQUIRE(area->top_padding == light_theme().item_spacing);
    REQUIRE(area->bottom_padding == light_theme().item_spacing);
    REQUIRE(area->implicit_width >= 200);
    REQUIRE(area->implicit_height >= light_theme().control_height);
    REQUIRE(area->color == light_theme().foreground);
    REQUIRE(area->placeholder_text_color == light_theme().foreground_muted);
    REQUIRE_FALSE(area->hovered);
    REQUIRE(area->hover_enabled);
}

TEST_CASE("text area grows with its lines and follows the window theme")
{
    runtime host_runtime;
    scene view{400, 300};
    auto area = view.content_item()->add<text_area>();
    area->text = "one";
    const auto single_line = *area->implicit_height;

    area->text = "one\ntwo\nthree\nfour";
    REQUIRE(area->line_count == 4);
    REQUIRE(area->implicit_height > single_line);
    REQUIRE(area->implicit_height ==
            Approx(*area->content_height + 2 * light_theme().item_spacing));

    area->color = 0x123456;
    view.theme = dark_theme();
    REQUIRE(area->color == circle::color{0x123456});
    REQUIRE(area->selection_color == dark_theme().selection);
    REQUIRE(area->placeholder_text_color == dark_theme().foreground_muted);
}

TEST_CASE("a wrapped text area scrolls horizontally to an unbreakable word")
{
    runtime host_runtime;
    scene view{400, 300};
    auto scroll = view.content_item()->add<scroll_area>();
    scroll->width = 200;
    scroll->height = 100;
    auto viewport = scroll->flickable_item();
    auto area = scroll->add_content<text_area>();
    area->wrap_mode = text_edit::word_wrap;
    area->focus = true;
    area->text = std::string(200, 'w');
    area->cursor_position = 200;

    REQUIRE(area->width == viewport->width);
    REQUIRE(scroll->content_width > viewport->width);
    REQUIRE(scroll->content_x > 0);
    REQUIRE(scroll->content_x <=
            *scroll->content_width - *viewport->width + 0.5f);
    REQUIRE(scroll->horizontal_scroll_bar()->size < 1.0f);

    area->text = "short";
    REQUIRE(scroll->content_width == viewport->width);
}

TEST_CASE("text area in a scroll area behaves like a QML ScrollView child")
{
    runtime host_runtime;
    scene view{400, 300};
    auto scroll = view.content_item()->add<scroll_area>();
    scroll->width = 200;
    scroll->height = 100;
    auto viewport = scroll->flickable_item();
    auto area = scroll->add_content<text_area>();
    REQUIRE(area->width == viewport->width);
    REQUIRE(area->height == viewport->height);

    area->focus = true;
    for (int line = 0; line < 12; ++line)
    {
        REQUIRE(press_key(view, key_code::return_key));
    }
    REQUIRE(area->height == area->implicit_height);
    REQUIRE(area->height > scroll->height);
    REQUIRE(scroll->content_y > 0);
    const auto caret = *area->cursor_rectangle;
    REQUIRE(caret.y >= *scroll->content_y);
    REQUIRE(caret.y + caret.height <=
            *scroll->content_y + *viewport->height + 0.5f);

    REQUIRE(press_key(view, key_code::page_up));
    REQUIRE(area->cursor_position > 0);
    REQUIRE(area->cursor_position < 12);
    REQUIRE(area->cursor_rectangle->y >= *scroll->content_y);

    area->text = std::string(200, 'x');
    REQUIRE(area->width > viewport->width);
    area->wrap_mode = text_edit::wrap_anywhere;
    REQUIRE(area->width == viewport->width);
}

TEST_CASE("Text controls clip their text to the padded area like Qt Quick")
{
    runtime host_runtime;
    scene view{300, 200};
    std::string lines;
    for (int line = 0; line < 10; ++line)
    {
        lines += "Overflowing line\n";
    }

    auto area = view.content_item()->add<text_area>();
    area->text = lines;
    area->width = 150;
    area->height = 40;
    view.content_item()->polish_tree();
    REQUIRE(*area->implicit_height > 100);
    REQUIRE(opaque_pixels(*area, 0, 0, 150, 40) > 0);
    REQUIRE(opaque_pixels(*area, 0, 41, 300, 200) == 0);

    auto field = view.content_item()->add<text_field>();
    field->text = "A long single line that does not fit into the field";
    field->auto_scroll = false;
    field->width = 80;
    field->height = 30;
    view.content_item()->polish_tree();
    REQUIRE(opaque_pixels(*field, 0, 0, 80, 30) > 0);
    REQUIRE(opaque_pixels(*field, 82, 0, 300, 200) == 0);
}

TEST_CASE("text area implicit width includes its placeholder like Qt Quick")
{
    runtime host_runtime;
    scene view{400, 300};
    auto area = view.content_item()->add<text_area>();
    const auto empty_width = *area->implicit_width;
    area->placeholder_text = std::string(80, 'x');
    REQUIRE(*area->implicit_width > empty_width + 100);
    area->placeholder_text = "";
    REQUIRE(area->implicit_width == empty_width);
}

TEST_CASE("scroll area takes its implicit size from its text area like Qt "
          "Quick")
{
    runtime host_runtime;
    scene view{400, 300};
    auto scroll = view.content_item()->add<scroll_area>();
    scroll->width = 200;
    scroll->height = 100;
    auto area = scroll->add_content<text_area>();
    REQUIRE(scroll->implicit_width == area->implicit_width);
    REQUIRE(scroll->implicit_height == area->implicit_height);

    area->text = "1\n2\n3\n4\n5\n6\n7\n8\n9\n10";
    REQUIRE(*scroll->implicit_height > 100);
    REQUIRE(scroll->implicit_height == area->implicit_height);

    std::string words;
    for (int word = 0; word < 40; ++word)
    {
        words += "word ";
    }
    area->text = words;
    REQUIRE(*scroll->implicit_width > 200);
    area->wrap_mode = text_edit::wrap;
    REQUIRE(*scroll->implicit_width <= 200);
    REQUIRE(scroll->implicit_width == area->implicit_width);
}
