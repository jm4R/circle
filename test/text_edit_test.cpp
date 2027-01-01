#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/text_edit.hpp>

#include <catch2/catch.hpp>

using namespace circle;

namespace {

class clipboard_scene : public scene
{
public:
    clipboard_scene(unit width, unit height) : scene{width, height}
    {
        circle::platform_services services;
        services.read_clipboard = [this] { return clipboard; };
        services.write_clipboard = [this](std::string_view text) {
            clipboard = text;
        };
        set_platform_services(std::move(services));
    }

    std::string clipboard;
};

bool press_key(scene& view, key_code key,
               key_modifiers modifiers = key_modifiers::none)
{
    key_event ev;
    ev.type = key_event_type::press;
    ev.key = key;
    ev.modifiers = modifiers;
    view.send_key_event(ev);
    return ev.accepted;
}

void type_text(scene& view, const std::string& value)
{
    text_input_event ev{value};
    view.send_text_input_event(ev);
}

void click(scene& view, point position, std::uint8_t click_count = 1)
{
    pointer_event ev;
    ev.type = pointer_event_type::press;
    ev.position = position;
    ev.button = mouse_button::left;
    ev.buttons = mouse_buttons::left;
    ev.click_count = click_count;
    view.send_pointer_event(ev);
    ev.type = pointer_event_type::release;
    ev.buttons = mouse_buttons::none;
    view.send_pointer_event(ev);
}

struct editing_fixture
{
    runtime host_runtime;
    clipboard_scene view{400, 300};
    tracking_ptr<text_edit> edit = view.content_item()->add<text_edit>();

    editing_fixture()
    {
        edit->width = 300;
        edit->height = 200;
        edit->font.pixel_size = 16;
        edit->focus = true;
    }

    point center_of(int position) const
    {
        const auto area = edit->position_to_rectangle(position);
        return {area.x, area.y + area.height / 2};
    }
};

} // namespace

TEST_CASE("text edit uses the QML TextEdit defaults")
{
    trackable<text_edit> edit;
    REQUIRE(edit->wrap_mode == text_edit::no_wrap);
    REQUIRE(edit->tab_stop_distance == 80);
    REQUIRE(edit->select_by_keyboard);
    REQUIRE(edit->select_by_mouse);
    REQUIRE(edit->line_count == 1);
    REQUIRE(edit->vertical_alignment == text_edit::align_top);

    edit->text = "one\r\ntwo\rthree";
    REQUIRE(edit->text == "one\ntwo\nthree");
    REQUIRE(edit->line_count == 3);
    REQUIRE(edit->cursor_position == 0);
}

TEST_CASE("text edit measures lines and wraps within its width")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "first line\nsecond";
    REQUIRE(edit.line_count == 2);
    const auto line_height = *edit.content_height / 2;
    REQUIRE(line_height > 0);
    REQUIRE(edit.position_to_rectangle(11).y == Approx(line_height));
    REQUIRE(edit.position_to_rectangle(11).x == Approx(0));

    edit.text = "one two three";
    const auto natural_width = *edit.implicit_width;
    edit.wrap_mode = text_edit::word_wrap;
    edit.width = natural_width * 0.7f;
    REQUIRE(edit.line_count == 2);
    REQUIRE(edit.implicit_width == Approx(natural_width));
    REQUIRE(edit.implicit_height == Approx(2 * line_height));
    REQUIRE(edit.content_width <= edit.width);

    edit.padding = 5;
    REQUIRE(edit.position_to_rectangle(0).x == Approx(5));
    REQUIRE(edit.position_to_rectangle(0).y == Approx(5));
}

TEST_CASE("text edit wraps at a zero text width but not at a negative one")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "ab\ncd";
    edit.wrap_mode = text_edit::wrap_anywhere;
    edit.width = 0;
    REQUIRE(edit.line_count == 4);
    edit.width = -10;
    REQUIRE(edit.line_count == 2);
    REQUIRE(edit.implicit_height == Approx(*edit.content_height));

    // The text width is the width minus the horizontal padding.
    edit.left_padding = 5;
    edit.right_padding = 5;
    edit.width = 10;
    REQUIRE(edit.line_count == 4);
    edit.width = 9.5f;
    REQUIRE(edit.line_count == 2);
    edit.text = "abc\nd";
    REQUIRE(edit.cursor_rectangle->y == Approx(0));
    REQUIRE(edit.position_to_rectangle(3).x > edit.position_to_rectangle(2).x);
}

TEST_CASE("text edit inserts line breaks and tabs from the keyboard")
{
    int finished = 0;
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.editing_finished += [&] { ++finished; };

    type_text(fixture.view, "ab");
    REQUIRE(press_key(fixture.view, key_code::return_key));
    type_text(fixture.view, "c");
    REQUIRE(press_key(fixture.view, key_code::tab));
    REQUIRE(edit.text == "ab\nc\t");
    REQUIRE(edit.line_count == 2);
    REQUIRE(finished == 0);

    // Like QTextDocument, typing after a line break is one undo step.
    REQUIRE(press_key(fixture.view, key_code::z, key_modifiers::control));
    REQUIRE(edit.text == "ab\n");

    // Like QQuickTextEdit, only a plain or shifted Return/Enter breaks the
    // line; with Ctrl, Alt or Meta the key is left to the parents.
    edit.text = "x";
    edit.cursor_position = 1;
    REQUIRE(
        press_key(fixture.view, key_code::return_key, key_modifiers::shift));
    for (auto modifiers : {key_modifiers::left_control, key_modifiers::left_alt,
                           key_modifiers::left_meta})
    {
        REQUIRE_FALSE(press_key(fixture.view, key_code::return_key, modifiers));
        REQUIRE_FALSE(
            press_key(fixture.view, key_code::keypad_enter, modifiers));
    }
    REQUIRE(edit.text == "x\n");

    edit.focus = false;
    REQUIRE(finished == 1);

    edit.read_only = true;
    edit.focus = true;
    REQUIRE_FALSE(press_key(fixture.view, key_code::return_key));
    REQUIRE_FALSE(press_key(fixture.view, key_code::tab));
}

TEST_CASE("text edit moves vertically keeping the preferred column")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "abcdef\nab\nabcdef";
    edit.cursor_position = 5;

    REQUIRE(press_key(fixture.view, key_code::down));
    REQUIRE(edit.cursor_position == 9);
    REQUIRE(press_key(fixture.view, key_code::down));
    REQUIRE(edit.cursor_position == 15);
    REQUIRE(press_key(fixture.view, key_code::up));
    REQUIRE(press_key(fixture.view, key_code::up));
    REQUIRE(edit.cursor_position == 5);
    // Like QQuickTextEdit, Up on the first line leaves the cursor alone and
    // the unused key goes on to the parent.
    REQUIRE_FALSE(press_key(fixture.view, key_code::up));
    REQUIRE(edit.cursor_position == 5);
    press_key(fixture.view, key_code::down);
    press_key(fixture.view, key_code::down);
    REQUIRE_FALSE(press_key(fixture.view, key_code::down));
    REQUIRE(edit.cursor_position == 15);
    edit.cursor_position = 0;

    REQUIRE(press_key(fixture.view, key_code::end));
    REQUIRE(edit.cursor_position == 6);
    REQUIRE(press_key(fixture.view, key_code::end, key_modifiers::control));
    REQUIRE(edit.cursor_position == 16);
    REQUIRE(press_key(fixture.view, key_code::home));
    REQUIRE(edit.cursor_position == 10);
    REQUIRE(press_key(fixture.view, key_code::page_up));
    REQUIRE(edit.cursor_position == 0);
}

TEST_CASE("text edit leaves unused arrow keys to its parents like Qt Quick")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    std::string parent_keys;
    fixture.view.content_item()->key_pressed.connect([&](key_event& ev) {
        parent_keys += ev.key == key_code::up     ? "U"
                       : ev.key == key_code::down ? "D"
                       : ev.key == key_code::left ? "L"
                                                  : "R";
    });
    const auto shift = key_modifiers::left_shift;
    edit.text = "abc\ndef";

    edit.cursor_position = 1;
    REQUIRE_FALSE(press_key(fixture.view, key_code::up));
    REQUIRE_FALSE(press_key(fixture.view, key_code::up, shift));
    REQUIRE(edit.selection_start == edit.selection_end);
    edit.cursor_position = 0;
    REQUIRE_FALSE(press_key(fixture.view, key_code::left));
    REQUIRE_FALSE(press_key(fixture.view, key_code::left, shift));
    edit.cursor_position = 5;
    REQUIRE_FALSE(press_key(fixture.view, key_code::down));
    REQUIRE(edit.cursor_position == 5);
    REQUIRE(parent_keys == "UULLD");

    // Shift+Down on the last line selects to the end (QTextCursor::End).
    REQUIRE(press_key(fixture.view, key_code::down, shift));
    REQUIRE(edit.selection_start == 5);
    REQUIRE(edit.selection_end == 7);
    REQUIRE_FALSE(press_key(fixture.view, key_code::down, shift));
    REQUIRE(press_key(fixture.view, key_code::left));
    REQUIRE(edit.cursor_position == 5);
    REQUIRE(edit.selection_start == edit.selection_end);
    edit.cursor_position = 7;
    REQUIRE_FALSE(press_key(fixture.view, key_code::right));
    REQUIRE(press_key(fixture.view, key_code::left));
    REQUIRE(parent_keys == "UULLDDR");
}

TEST_CASE("text edit keyboard selection honors select_by_keyboard")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "one\ntwo";

    REQUIRE(press_key(fixture.view, key_code::down, key_modifiers::shift));
    REQUIRE(edit.selected_text == "one\n");
    REQUIRE(press_key(fixture.view, key_code::c, key_modifiers::control));
    REQUIRE(fixture.view.clipboard == "one\n");

    edit.select_by_keyboard = false;
    edit.cursor_position = 0;
    REQUIRE_FALSE(
        press_key(fixture.view, key_code::right, key_modifiers::shift));
    REQUIRE(edit.selected_text->empty());
    REQUIRE(edit.cursor_position == 0);
}

TEST_CASE("text edit select_by_keyboard follows read_only until assigned")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "one\ntwo\nthree";
    edit.force_active_focus();

    edit.read_only = true;
    REQUIRE_FALSE(edit.select_by_keyboard);
    for (const auto key :
         {key_code::down, key_code::right, key_code::end, key_code::page_down})
    {
        REQUIRE_FALSE(press_key(fixture.view, key));
    }
    REQUIRE_FALSE(
        press_key(fixture.view, key_code::end, key_modifiers::control));
    REQUIRE_FALSE(
        press_key(fixture.view, key_code::down, key_modifiers::shift));
    REQUIRE(edit.cursor_position == 0);
    REQUIRE(edit.selected_text->empty());
    REQUIRE(press_key(fixture.view, key_code::a, key_modifiers::control));
    REQUIRE(edit.selected_text == "one\ntwo\nthree");

    edit.read_only = false;
    REQUIRE(edit.select_by_keyboard);
    edit.cursor_position = 0;
    REQUIRE(press_key(fixture.view, key_code::down));
    REQUIRE(edit.cursor_position == 4);

    edit.select_by_keyboard = false;
    edit.read_only = true;
    edit.read_only = false;
    REQUIRE_FALSE(edit.select_by_keyboard);
    edit.cursor_position = 0;
    REQUIRE_FALSE(press_key(fixture.view, key_code::down));
    REQUIRE(edit.cursor_position == 0);
}

TEST_CASE("text edit pastes multi-line text and appends paragraphs")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    fixture.view.clipboard = "x\r\ny";
    REQUIRE(press_key(fixture.view, key_code::v, key_modifiers::control));
    REQUIRE(edit.text == "x\ny");

    edit.append("z");
    REQUIRE(edit.text == "x\ny\nz");
    edit.clear();
    edit.append("only");
    REQUIRE(edit.text == "only");
}

TEST_CASE("text edit maps positions across lines and selects with clicks")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "alpha beta\ngamma delta";
    edit.focus = false;

    const auto second_line = fixture.center_of(14);
    REQUIRE(edit.position_at(second_line.x, second_line.y) == 14);

    click(fixture.view, second_line);
    REQUIRE(edit.focus);
    REQUIRE(edit.cursor_position == 14);

    click(fixture.view, fixture.center_of(8), 2);
    REQUIRE(edit.selected_text == "beta");

    click(fixture.view, fixture.center_of(13), 3);
    REQUIRE(edit.selected_text == "gamma delta");
}

TEST_CASE("text edit places input-method text on the cursor line")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "one\ntwo";
    edit.cursor_position = 7;
    const auto committed_caret = *edit.cursor_rectangle;

    input_method_event composition{"żą", 2, 0};
    fixture.view.send_input_method_event(composition);
    REQUIRE(edit.input_method_composing);
    REQUIRE(edit.cursor_rectangle->y == Approx(committed_caret.y));
    REQUIRE(edit.cursor_rectangle->x > committed_caret.x);
    REQUIRE(edit.text == "one\ntwo");

    text_input_event committed{"żą"};
    fixture.view.send_text_input_event(committed);
    REQUIRE(edit.text == "one\ntwożą");
    REQUIRE_FALSE(edit.input_method_composing);
}

TEST_CASE("text edit word moves stop at line breaks like QTextCursor")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    const auto ctrl = key_modifiers::control;
    edit.text = "abc def\nghi";
    edit.cursor_position = 8;
    press_key(fixture.view, key_code::left, ctrl);
    REQUIRE(edit.cursor_position == 7);
    press_key(fixture.view, key_code::right, ctrl);
    REQUIRE(edit.cursor_position == 8);
    press_key(fixture.view, key_code::backspace, ctrl);
    REQUIRE(edit.text == "abc defghi");

    edit.text = "abc  \n  def";
    edit.cursor_position = 8;
    press_key(fixture.view, key_code::backspace, ctrl);
    REQUIRE(edit.text == "abc  \ndef");
    REQUIRE(edit.cursor_position == 6);
}

TEST_CASE("application key handlers run before the item's own like QML Keys")
{
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    int sent = 0;
    edit.key_pressed += [&](key_event& ev) {
        if (ev.key == key_code::return_key &&
            (ev.modifiers & key_modifiers::shift) == key_modifiers::none)
        {
            ++sent;
            ev.accepted = true;
        }
    };
    type_text(fixture.view, "hi");
    REQUIRE(press_key(fixture.view, key_code::return_key));
    REQUIRE(sent == 1);
    REQUIRE(edit.text == "hi");
    REQUIRE(
        press_key(fixture.view, key_code::return_key, key_modifiers::shift));
    REQUIRE(edit.text == "hi\n");
}

TEST_CASE("text edit leaves navigation keys with Alt or Meta to its parents")
{
    // Like QQuickTextEdit, whose key sequences for cursor movement have no
    // Alt or Meta variant on Linux and Windows.
    editing_fixture fixture;
    auto& edit = *fixture.edit;
    edit.text = "one two\ntwo three\nthree four";
    for (auto modifiers : {key_modifiers::left_alt, key_modifiers::left_meta,
                           key_modifiers::left_alt | key_modifiers::left_shift})
    {
        for (auto key : {key_code::up, key_code::down, key_code::left,
                         key_code::right, key_code::home, key_code::end,
                         key_code::page_up, key_code::page_down})
        {
            edit.cursor_position = 12;
            REQUIRE_FALSE(press_key(fixture.view, key, modifiers));
            REQUIRE(edit.cursor_position == 12);
            REQUIRE(edit.selection_start == edit.selection_end);
        }
    }
}
