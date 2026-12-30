#include <circle/controls/label.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("text field is a text input with the TextInput surface")
{
    trackable<text_field> field;
    text_input& input = *field;
    field->text = "Circle";
    REQUIRE(input.text == "Circle");
    REQUIRE(field->length == 6);

    field->read_only = true;
    REQUIRE(input.read_only);

    int finishes = 0;
    field->editing_finished += [&] { ++finishes; };
    input.editing_finished();
    REQUIRE(finishes == 1);
}

TEST_CASE("text field applies theme padding and alignment")
{
    trackable<text_field> field;
    field->width = 200;
    field->height = 40;

    REQUIRE(field->left_padding == light_theme().horizontal_padding);
    REQUIRE(field->right_padding == light_theme().horizontal_padding);
    REQUIRE(field->vertical_alignment == text_input::align_vcenter);
    REQUIRE(field->implicit_height == light_theme().control_height);
    REQUIRE(field->implicit_width >= 180);
    REQUIRE(field->color == light_theme().foreground);
    REQUIRE(field->selection_color == light_theme().selection);
    REQUIRE(field->font.pixel_size == light_theme().control_font_size);
}

TEST_CASE("text field implicit width stays at its background width")
{
    trackable<text_field> field;
    const auto background_width = *field->implicit_width;
    field->text = std::string(200, 'x');
    REQUIRE(field->implicit_width == background_width);
}

TEST_CASE("text field keeps explicitly assigned styling across state changes")
{
    trackable<text_field> field;
    field->color = 0x123456;
    field->left_padding = 3;
    field->enabled = false;

    REQUIRE(field->color == circle::color{0x123456});
    REQUIRE(field->left_padding == 3);
    REQUIRE(field->right_padding == light_theme().horizontal_padding);
    REQUIRE(field->placeholder_text_color == light_theme().foreground_disabled);

    field->enabled = true;
    REQUIRE(field->placeholder_text_color == light_theme().foreground_muted);
}

TEST_CASE("explicit control fonts survive a theme that passes through them")
{
    runtime host_runtime;
    scene view{400, 200};
    auto field = view.content_item()->add<text_field>();
    field->font.pixel_size = 28;
    auto heading = view.content_item()->add<label>();
    heading->font.pixel_size = 28;
    auto follower = view.content_item()->add<label>();

    // Qt: an assigned font attribute never inherits again.
    auto palette = light_theme();
    palette.control_font_size = 28;
    view.theme = palette;
    REQUIRE(follower->font.pixel_size == 28);
    palette.control_font_size = 14;
    view.theme = palette;
    REQUIRE(field->font.pixel_size == 28);
    REQUIRE(heading->font.pixel_size == 28);
    REQUIRE(follower->font.pixel_size == 14);
}

TEST_CASE("text field tracks hover as read-only state")
{
    runtime host_runtime;
    scene view{300, 100};
    auto field = view.content_item()->add<text_field>();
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

TEST_CASE("text field aligns its placeholder like the QML Basic style")
{
    runtime host_runtime;
    scene view{400, 160};
    const auto add_field = [&](unit y, unit width,
                               text_input::h_alignment_t alignment,
                               const std::string& placeholder) {
        auto field = view.content_item()->add<text_field>();
        field->y = y;
        field->width = width;
        field->height = 40;
        field->horizontal_alignment = alignment;
        field->placeholder_text = placeholder;
        return field;
    };
    auto right = add_field(0, 200, text_input::align_right, "Placeholder");
    auto centered =
        add_field(60, 200, text_input::align_hcenter, "Placeholder");
    auto narrow = add_field(120, 60, text_input::align_right,
                            "A much longer placeholder");

    raster_target target{400, 160};
    // First and last columns with dark ink in the rows of a field, skipping
    // its border.
    const auto ink = [&](unit top) {
        int first = -1, last = -1;
        for (int y = int(top) + 8; y < int(top) + 32; ++y)
        {
            const auto* row =
                static_cast<const std::uint8_t*>(target.pixels()) +
                y * target.row_bytes();
            for (int x = 3; x < 400; ++x)
            {
                const auto* p = row + x * 4;
                if (p[0] + p[1] + p[2] < 450 && x != 199 && x != 198 &&
                    x != 59 && x != 58)
                {
                    first = first < 0 ? x : std::min(first, x);
                    last = std::max(last, x);
                }
            }
        }
        return std::pair<int, int>{first, last};
    };
    REQUIRE(view.render(target) == render_result::rendered);
    const auto [right_first, right_last] = ink(0);
    CHECK(right_first > 100);
    CHECK(right_last <= int(200 - *right->right_padding) + 1);
    const auto [center_first, center_last] = ink(60);
    CHECK(center_first > 40);
    CHECK(std::abs((center_first + center_last) / 2 - 100) <= 6);
    const auto [narrow_first, narrow_last] = ink(120);
    CHECK(narrow_first <= int(*narrow->left_padding) + 3);
    CHECK(narrow_last <= int(60 - *narrow->right_padding) + 1);

    centered->force_active_focus();
    REQUIRE(view.render(target) == render_result::rendered);
    const auto [focused_first, focused_last] = ink(60);
    CHECK(focused_last - focused_first <= 3);
}

TEST_CASE("text field aligns a right-to-left placeholder by its own direction")
{
    runtime host_runtime;
    scene view{400, 100};
    const auto add_field = [&](unit y, const std::string& placeholder) {
        auto field = view.content_item()->add<text_field>();
        field->y = y;
        field->width = 300;
        field->height = 40;
        field->placeholder_text = placeholder;
        return field;
    };
    auto hebrew = add_field(0, "רחוב ומספר בית");
    auto latin = add_field(50, "Street");
    REQUIRE(*hebrew->effective_horizontal_alignment == text_input::align_left);

    raster_target target{400, 100};
    const auto ink = [&](unit top) {
        int first = -1, last = -1;
        for (int y = int(top) + 8; y < int(top) + 32; ++y)
        {
            const auto* row =
                static_cast<const std::uint8_t*>(target.pixels()) +
                y * target.row_bytes();
            for (int x = 4; x < 296; ++x)
            {
                const auto* p = row + x * 4;
                if (p[0] + p[1] + p[2] < 450)
                {
                    first = first < 0 ? x : std::min(first, x);
                    last = std::max(last, x);
                }
            }
        }
        return std::pair<int, int>{first, last};
    };
    REQUIRE(view.render(target) == render_result::rendered);
    const auto [hebrew_first, hebrew_last] = ink(0);
    CHECK(hebrew_first > 150);
    CHECK(hebrew_last <= int(300 - *hebrew->right_padding) + 1);
    const auto [latin_first, latin_last] = ink(50);
    CHECK(latin_first <= int(*latin->left_padding) + 3);
    CHECK(latin_last < 150);

    // An explicit alignment wins over the direction.
    hebrew->horizontal_alignment = text_input::align_hcenter;
    hebrew->horizontal_alignment = text_input::align_left;
    REQUIRE(view.render(target) == render_result::rendered);
    CHECK(ink(0).first <= int(*hebrew->left_padding) + 3);
}
