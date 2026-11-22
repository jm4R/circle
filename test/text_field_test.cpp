#include <circle/controls/text_field.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("text field is a text input with the TextInput surface")
{
    text_field field;
    text_input& input = field;
    field.text = "Circle";
    REQUIRE(input.text == "Circle");
    REQUIRE(field.length == 6);

    field.read_only = true;
    REQUIRE(input.read_only);

    int finishes = 0;
    field.editing_finished += [&] { ++finishes; };
    input.editing_finished();
    REQUIRE(finishes == 1);
}

TEST_CASE("text field applies theme padding and alignment")
{
    text_field field;
    field.width = 200;
    field.height = 40;

    REQUIRE(field.left_padding == light_theme().horizontal_padding);
    REQUIRE(field.right_padding == light_theme().horizontal_padding);
    REQUIRE(field.vertical_alignment == text_input::align_vcenter);
    REQUIRE(field.implicit_height == light_theme().control_height);
    REQUIRE(field.implicit_width >= 180);
    REQUIRE(field.color == light_theme().foreground);
    REQUIRE(field.selection_color == light_theme().selection);
    REQUIRE(field.font.pixel_size == light_theme().control_font_size);
}

TEST_CASE("text field implicit width stays at its background width")
{
    text_field field;
    const auto background_width = *field.implicit_width;
    field.text = std::string(200, 'x');
    REQUIRE(field.implicit_width == background_width);
}

TEST_CASE("text field keeps explicitly assigned styling across state changes")
{
    text_field field;
    field.color = 0x123456;
    field.left_padding = 3;
    field.enabled = false;

    REQUIRE(field.color == circle::color{0x123456});
    REQUIRE(field.left_padding == 3);
    REQUIRE(field.right_padding == light_theme().horizontal_padding);
    REQUIRE(field.placeholder_text_color == light_theme().foreground_disabled);

    field.enabled = true;
    REQUIRE(field.placeholder_text_color == light_theme().foreground_muted);
}

TEST_CASE("text field tracks hover as read-only state")
{
    runtime host_runtime;
    scene view{300, 100};
    auto field = view.content_item->add<text_field>();
    field->width = 200;
    REQUIRE_FALSE(field->hovered);
    REQUIRE(field->hover_enabled);

    const auto move_to = [&](point position) {
        pointer_event pointer;
        pointer.type = pointer_event_type::move;
        pointer.position = position;
        view.send_pointer_event(pointer);
    };
    move_to({20, 10});
    REQUIRE(field->hovered);
    move_to({250, 10});
    REQUIRE_FALSE(field->hovered);

    field->hover_enabled = false;
    move_to({20, 10});
    REQUIRE_FALSE(field->hovered);
}

TEST_CASE("text field follows the enabled state of its ancestors")
{
    auto panel = make_ptr<item>();
    auto field = panel->add<text_field>();

    panel->enabled = false;
    REQUIRE(field->color == light_theme().foreground_disabled);
    REQUIRE(field->placeholder_text_color == light_theme().foreground_disabled);

    panel->enabled = true;
    REQUIRE(field->color == light_theme().foreground);

    field->enabled = false;
    panel->enabled = false;
    panel->enabled = true;
    REQUIRE(field->color == light_theme().foreground_disabled);
}
