#include <circle/render_target.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/shortcut.hpp>
#include <circle/text_edit.hpp>
#include <circle/text_input.hpp>
#include <circle/utils/utf8.hpp>

#include <catch2/catch.hpp>

#include <type_traits>
#include <vector>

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

bool send_pointer(scene& view, pointer_event_type type, point position,
                  mouse_buttons buttons, std::uint8_t click_count = 1,
                  key_modifiers modifiers = key_modifiers::none)
{
    pointer_event ev;
    ev.type = type;
    ev.position = position;
    ev.button = mouse_button::left;
    ev.buttons = buttons;
    ev.click_count = click_count;
    ev.modifiers = modifiers;
    view.send_pointer_event(ev);
    return ev.accepted;
}

struct editing_fixture
{
    runtime host_runtime;
    clipboard_scene view{400, 100};
    tracking_ptr<text_input> input = view.content_item()->add<text_input>();

    editing_fixture()
    {
        input->width = 300;
        input->height = 30;
        input->font.pixel_size = 16;
        input->focus = true;
    }
};

} // namespace

TEST_CASE("text input focused before entering a scene receives text input")
{
    runtime host_runtime;
    clipboard_scene view{400, 100};
    auto input = make_ptr<text_input>();
    input->focus = true;
    view.content_item()->add(input);
    REQUIRE(view.active_focus_item().get() == input.get());

    type_text(view, "typed");
    REQUIRE(input->text == "typed");
}

TEST_CASE("text input positions count UTF-16 code units like QML")
{
    trackable<text_input> input;
    input->text = "aą🙂b";

    REQUIRE(input->length == 5);
    REQUIRE(input->cursor_position == 5);

    input->cursor_position = 2;
    REQUIRE(input->cursor_position == 2);
    input->cursor_position = 3;
    REQUIRE(input->cursor_position == 2);

    input->select(1, 4);
    REQUIRE(input->selection_start == 1);
    REQUIRE(input->selection_end == 4);
    REQUIRE(input->selected_text == "ą🙂");
    REQUIRE(input->cursor_position == 4);
    REQUIRE(input->get_text(4, 1) == "ą🙂");
}

TEST_CASE("text input maps UTF-16 positions across long text")
{
    trackable<text_input> input;
    std::string text;
    while (text.size() < 20000)
    {
        text += "ab🙂cą";
    }
    input->text = text;
    REQUIRE(input->length == circle::utf8::utf16_length(text));

    for (int position = 0; position <= *input->length; position += 37)
    {
        input->cursor_position = position;
        const auto expected = circle::utf8::utf16_length(
            text, circle::utf8::byte_offset_for_utf16(text, position));
        REQUIRE(input->cursor_position == expected);
        input->select(position, *input->length);
        REQUIRE(
            input->selected_text ==
            text.substr(circle::utf8::byte_offset_for_utf16(text, position)));
    }
}

TEST_CASE("text input programmatic text moves the cursor to the end")
{
    trackable<text_input> input;
    input->text = "hello";
    input->cursor_position = 1;
    input->text = "world!";
    REQUIRE(input->cursor_position == 6);
    REQUIRE(input->selected_text->empty());
    REQUIRE_FALSE(input->can_undo);
}

TEST_CASE("text input editing methods keep the cursor and selection")
{
    trackable<text_input> input;
    input->text = "hello world";
    input->select(6, 11);

    input->insert(0, ">> ");
    REQUIRE(input->text == ">> hello world");
    REQUIRE(input->selected_text == "world");

    input->remove(0, 3);
    REQUIRE(input->text == "hello world");
    REQUIRE(input->selected_text == "world");
    REQUIRE(input->can_undo);

    input->deselect();
    REQUIRE(input->selection_start == input->selection_end);
    input->cursor_position = 2;
    input->select_word();
    REQUIRE(input->selected_text == "hello");

    input->move_cursor_selection(8, text_input::select_words);
    REQUIRE(input->selected_text == "hello world");

    input->clear();
    REQUIRE(input->text->empty());
    input->undo();
    REQUIRE(input->text == "hello world");
    input->redo();
    REQUIRE(input->text->empty());
}

TEMPLATE_TEST_CASE("Programmatic insertion shifts both selection endpoints",
                   "[text]", text_input, text_edit)
{
    TestType editor;
    editor.text = "ab🎻de";

    SECTION("Insertion at the start of a forward selection")
    {
        editor.select(2, 5);
        editor.insert(2, "Z");
        REQUIRE(editor.text == "abZ🎻de");
        REQUIRE(editor.selected_text == "🎻d");
        REQUIRE(editor.selection_start == 3);
        REQUIRE(editor.selection_end == 6);
        REQUIRE(editor.cursor_position == 6);
    }

    SECTION("Insertion at the end of a backward selection")
    {
        editor.select(5, 2);
        editor.insert(5, "Z");
        REQUIRE(editor.text == "ab🎻dZe");
        REQUIRE(editor.selected_text == "🎻dZ");
        REQUIRE(editor.selection_start == 2);
        REQUIRE(editor.selection_end == 6);
        REQUIRE(editor.cursor_position == 2);
    }
}

TEST_CASE("text input maximum length truncates programmatic and typed text")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.maximum_length = 4;
    input.text = "abcdef";
    REQUIRE(input.text == "abcd");

    input.cursor_position = 2;
    type_text(fixture.view, "xyz");
    REQUIRE(input.text == "abcd");

    input.select(0, 2);
    type_text(fixture.view, "xyz");
    REQUIRE(input.text == "xycd");
}

TEST_CASE("text input distinguishes user edits from programmatic changes")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    int edits = 0;
    input.text_edited += [&] { ++edits; };

    input.text = "abc";
    input.insert(0, "x");
    REQUIRE(edits == 0);

    type_text(fixture.view, "d");
    REQUIRE(input.text == "xabcd");
    REQUIRE(edits == 1);

    REQUIRE(press_key(fixture.view, key_code::backspace));
    REQUIRE(input.text == "xabc");
    REQUIRE(edits == 2);

    REQUIRE(press_key(fixture.view, key_code::left));
    REQUIRE(edits == 2);
}

TEST_CASE("text input Enter emits accepted and editing_finished and propagates")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    int accepted = 0;
    int finished = 0;
    input.accepted += [&] { ++accepted; };
    input.editing_finished += [&] { ++finished; };

    REQUIRE_FALSE(press_key(fixture.view, key_code::return_key));
    REQUIRE(accepted == 1);
    REQUIRE(finished == 1);

    input.focus = false;
    REQUIRE(accepted == 1);
    REQUIRE(finished == 2);
}

TEST_CASE("text input keeps printable keys from its parents like Qt Quick")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    std::vector<key_code> parent_keys;
    fixture.view.content_item()->key_pressed.connect(
        [&](key_event& ev) { parent_keys.push_back(ev.key); });

    REQUIRE(press_key(fixture.view, key_code::j));
    REQUIRE(press_key(fixture.view, key_code::space));
    REQUIRE(press_key(fixture.view, key_code::a, key_modifiers::left_shift));
    REQUIRE(parent_keys.empty());

    REQUIRE_FALSE(press_key(fixture.view, key_code::j, key_modifiers::control));
    REQUIRE_FALSE(press_key(fixture.view, key_code::j, key_modifiers::alt));
    REQUIRE_FALSE(press_key(fixture.view, key_code::up));
    REQUIRE_FALSE(press_key(fixture.view, key_code::f1));
    REQUIRE_FALSE(press_key(fixture.view, key_code::escape));
    REQUIRE(parent_keys == std::vector<key_code>{key_code::j, key_code::j,
                                                 key_code::up, key_code::f1,
                                                 key_code::escape});

    input.text = "ab";
    input.maximum_length = 2;
    REQUIRE(press_key(fixture.view, key_code::k));

    parent_keys.clear();
    input.read_only = true;
    REQUIRE_FALSE(press_key(fixture.view, key_code::j));
    REQUIRE(parent_keys == std::vector<key_code>{key_code::j});
}

TEST_CASE("text input drops its selection on focus loss unless persistent")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "circle";
    input.select_all();
    input.focus = false;
    REQUIRE(input.selected_text->empty());

    input.persistent_selection = true;
    input.focus = true;
    input.select_all();
    input.focus = false;
    REQUIRE(input.selected_text == "circle");
}

TEST_CASE("text input keyboard selection, clipboard and undo")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "one two";
    input.cursor_position = 0;

    REQUIRE(press_key(fixture.view, key_code::right,
                      key_modifiers::control | key_modifiers::shift));
    REQUIRE(input.selected_text == "one ");
    REQUIRE(press_key(fixture.view, key_code::x, key_modifiers::control));
    REQUIRE(fixture.view.clipboard == "one ");
    REQUIRE(input.text == "two");

    REQUIRE(press_key(fixture.view, key_code::end));
    REQUIRE(press_key(fixture.view, key_code::v, key_modifiers::control));
    REQUIRE(input.text == "twoone ");

    REQUIRE(press_key(fixture.view, key_code::z, key_modifiers::control));
    REQUIRE(input.text == "two");
    REQUIRE(input.can_redo);
    REQUIRE(press_key(fixture.view, key_code::y, key_modifiers::control));
    REQUIRE(input.text == "twoone ");
}

TEST_CASE("text input does not copy masked text")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.echo_mode = text_input::password;
    input.text = "secret";
    input.select_all();
    input.copy();
    input.cut();
    REQUIRE(fixture.view.clipboard.empty());
    REQUIRE(input.text == "secret");
}

TEST_CASE("text input password echo on edit replaces text when typing starts")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.echo_mode = text_input::password_echo_on_edit;
    input.text = "old";
    REQUIRE(input.display_text == "•••");

    type_text(fixture.view, "n");
    REQUIRE(input.text == "n");
    REQUIRE(input.display_text == "n");

    input.focus = false;
    REQUIRE(input.display_text == "•");
}

TEST_CASE("text input selects with the mouse using platform click counts")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "alpha beta gamma";
    input.focus = false;

    const auto x_of = [&](int position) {
        return input.position_to_rectangle(position).x + 1;
    };

    REQUIRE(send_pointer(fixture.view, pointer_event_type::press,
                         {x_of(0) - 1, 10}, mouse_buttons::left));
    REQUIRE(input.focus);
    REQUIRE(send_pointer(fixture.view, pointer_event_type::move,
                         {x_of(5) - 1, 10}, mouse_buttons::left));
    send_pointer(fixture.view, pointer_event_type::release, {x_of(5) - 1, 10},
                 mouse_buttons::none);
    REQUIRE(input.selected_text == "alpha");

    send_pointer(fixture.view, pointer_event_type::press, {x_of(7), 10},
                 mouse_buttons::left, 2);
    send_pointer(fixture.view, pointer_event_type::release, {x_of(7), 10},
                 mouse_buttons::none, 2);
    REQUIRE(input.selected_text == "beta");

    send_pointer(fixture.view, pointer_event_type::press, {x_of(7), 10},
                 mouse_buttons::left, 3);
    send_pointer(fixture.view, pointer_event_type::release, {x_of(7), 10},
                 mouse_buttons::none, 3);
    REQUIRE(input.selected_text == "alpha beta gamma");

    input.select_by_mouse = false;
    send_pointer(fixture.view, pointer_event_type::press, {x_of(2) - 1, 10},
                 mouse_buttons::left);
    send_pointer(fixture.view, pointer_event_type::move, {x_of(8) - 1, 10},
                 mouse_buttons::left);
    send_pointer(fixture.view, pointer_event_type::release, {x_of(8) - 1, 10},
                 mouse_buttons::none);
    REQUIRE(input.selected_text->empty());
    REQUIRE(input.cursor_position == 2);
}

TEST_CASE("text input maps positions and auto-scrolls long text")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.width = 60;
    input.left_padding = 5;
    input.text = "a rather long line of text that overflows";
    REQUIRE(input.content_width > 60);
    REQUIRE(input.content_height > 0);

    const auto end_caret = *input.cursor_rectangle;
    REQUIRE(end_caret.x <= 60);
    REQUIRE(end_caret.x >= 5);

    input.cursor_position = 0;
    REQUIRE(input.cursor_rectangle->x == Approx(5.0f));
    REQUIRE(input.position_at(5.0f, 0.0f) == 0);

    const auto third = input.position_to_rectangle(3);
    REQUIRE(input.position_at(third.x, 0.0f) == 3);
}

TEST_CASE("text input scrolls the caret to the edge of its text area")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.left_padding = 4;
    input.right_padding = 4;
    input.text = "a rather long line of text that overflows";

    input.width = 68;
    REQUIRE(input.cursor_rectangle->x == Approx(64.0f));
    input.width = 0;
    REQUIRE(input.cursor_rectangle->x == Approx(4.0f));
    input.width = -10;
    REQUIRE(input.cursor_rectangle->x == Approx(4.0f));
    type_text(fixture.view, "x");
    REQUIRE(input.cursor_rectangle->x == Approx(4.0f));
}

TEST_CASE("text input vertical alignment and padding shape the layout")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "Circle";
    input.padding = 4;
    REQUIRE(input.implicit_width == Approx(*input.content_width + 8.0f));
    REQUIRE(input.implicit_height == Approx(*input.content_height + 8.0f));
    REQUIRE(input.cursor_rectangle->y == Approx(4.0f));

    input.vertical_alignment = text_input::align_bottom;
    REQUIRE(input.cursor_rectangle->y ==
            Approx(30.0f - 4.0f - *input.content_height));
}

TEST_CASE("Scenes publish input method state for the focused editor")
{
    runtime host_runtime;
    scene view{400, 100};
    std::vector<input_method_state> states;
    platform_services services;
    services.set_input_method_state = [&](const input_method_state& state) {
        states.push_back(state);
    };
    view.set_platform_services(services);
    raster_target target{400, 100};
    auto input = view.content_item()->add<text_input>();
    input->width = 300;
    input->height = 30;
    input->text = "zażółć wrold";
    input->force_active_focus();
    input->select(7, 12);
    view.render(target);

    const auto& state = view.input_method_query();
    REQUIRE(state.enabled);
    REQUIRE(state.surrounding_text == "zażółć wrold");
    REQUIRE(state.cursor_position == 12);
    REQUIRE(state.anchor_position == 7);
    REQUIRE(state.cursor_rectangle.height > 0);
    REQUIRE(states.size() == 1);

    text_input_event commit{"world"};
    commit.replacement_start = -5;
    commit.replacement_length = 5;
    input->deselect();
    view.send_text_input_event(commit);
    REQUIRE(input->text == "zażółć world");
    view.render(target);
    REQUIRE(states.size() == 2);
    REQUIRE(view.input_method_query().cursor_position == 12);

    input->echo_mode = text_input::password;
    view.render(target);
    REQUIRE(view.input_method_query().surrounding_text.empty());
    REQUIRE((view.input_method_query().hints &
             input_method_hints::hidden_text) != input_method_hints::none);

    input->focus = false;
    view.render(target);
    REQUIRE_FALSE(view.input_method_query().enabled);

    REQUIRE_FALSE(*view.input_panel_visible);
    view.set_input_panel_state(true, {0, 60, 400, 40});
    REQUIRE(*view.input_panel_visible);
    REQUIRE(view.input_panel_rectangle->y == 60);
}

TEST_CASE("text input word navigation stops at separators like Qt")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "foo.bar(baz, qux) end";
    input.cursor_position = 0;
    const auto ctrl = key_modifiers::left_control;
    std::vector<int> stops;
    for (int i = 0; i < 4; ++i)
    {
        press_key(fixture.view, key_code::right, ctrl);
        stops.push_back(*input.cursor_position);
    }
    REQUIRE(stops == std::vector<int>{3, 4, 7, 8});
    press_key(fixture.view, key_code::end);
    stops.clear();
    for (int i = 0; i < 4; ++i)
    {
        press_key(fixture.view, key_code::left, ctrl);
        stops.push_back(*input.cursor_position);
    }
    REQUIRE(stops == std::vector<int>{18, 16, 13, 11});

    press_key(fixture.view, key_code::end);
    press_key(fixture.view, key_code::backspace, ctrl);
    press_key(fixture.view, key_code::backspace, ctrl);
    REQUIRE(*input.text == "foo.bar(baz, qux");
    press_key(fixture.view, key_code::home);
    press_key(fixture.view, key_code::delete_key, ctrl);
    REQUIRE(*input.text == ".bar(baz, qux");
}

TEST_CASE("text input ignores Ctrl+Home and Ctrl+End like QQuickTextInput")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "hello world";
    input.cursor_position = 5;
    REQUIRE_FALSE(
        press_key(fixture.view, key_code::end, key_modifiers::left_control));
    REQUIRE_FALSE(
        press_key(fixture.view, key_code::home,
                  key_modifiers::left_control | key_modifiers::left_shift));
    REQUIRE(*input.cursor_position == 5);
    REQUIRE(input.selected_text->empty());
    REQUIRE(press_key(fixture.view, key_code::end, key_modifiers::left_shift));
    REQUIRE(*input.selected_text == " world");
}

TEST_CASE("text input leaves Ctrl+Shift+A/C/V/X/Y to shortcuts like Qt")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "hello world";
    input.select(6, 11);
    fixture.view.clipboard = "pasted";
    int activations = 0;
    shortcut copy_shortcut{fixture.view};
    copy_shortcut.sequences =
        std::vector<std::string>{"Ctrl+Shift+A", "Ctrl+Shift+C", "Ctrl+Shift+V",
                                 "Ctrl+Shift+X", "Ctrl+Shift+Y"};
    copy_shortcut.activated += [&] { ++activations; };
    const auto ctrl_shift =
        key_modifiers::left_control | key_modifiers::left_shift;
    for (const auto key :
         {key_code::a, key_code::c, key_code::v, key_code::x, key_code::y})
    {
        press_key(fixture.view, key, ctrl_shift);
    }
    REQUIRE(activations == 5);
    REQUIRE(*input.text == "hello world");
    REQUIRE(*input.selected_text == "world");
    REQUIRE(fixture.view.clipboard == "pasted");

    copy_shortcut.enabled = false;
    for (const auto key :
         {key_code::a, key_code::c, key_code::v, key_code::x, key_code::y})
    {
        REQUIRE_FALSE(press_key(fixture.view, key, ctrl_shift));
        REQUIRE_FALSE(
            press_key(fixture.view, key,
                      key_modifiers::left_control | key_modifiers::left_alt));
    }
    REQUIRE(*input.text == "hello world");
    REQUIRE(fixture.view.clipboard == "pasted");

    press_key(fixture.view, key_code::backspace);
    REQUIRE(*input.text == "hello ");
    press_key(fixture.view, key_code::z, key_modifiers::left_control);
    REQUIRE(*input.text == "hello world");
    REQUIRE(press_key(fixture.view, key_code::z, ctrl_shift));
    REQUIRE(*input.text == "hello ");
}

TEST_CASE("text input emits editing_finished before accepted like Qt")
{
    std::string log;
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "done";
    input.editing_finished += [&] { log += "F"; };
    input.accepted += [&] { log += "A"; };
    press_key(fixture.view, key_code::return_key);
    REQUIRE(log == "FA");
}

TEST_CASE("text input keeps pasted line breaks without width like Qt")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.maximum_length = 6;
    fixture.view.clipboard = "two\nlines";
    press_key(fixture.view, key_code::v, key_modifiers::left_control);
    REQUIRE(*input.text == "two\nli");

    tracking_ptr<text_input> plain =
        fixture.view.content_item()->add<text_input>();
    plain->font.pixel_size = 16;
    plain->text = "twoli";
    REQUIRE(*input.implicit_width == Approx(*plain->implicit_width));
}

TEST_CASE("text input undo merges typing and deleting runs like Qt")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    for (const char letter : std::string("hello world"))
    {
        type_text(fixture.view, std::string(1, letter));
    }
    press_key(fixture.view, key_code::backspace);
    press_key(fixture.view, key_code::backspace);
    REQUIRE(*input.text == "hello wor");
    press_key(fixture.view, key_code::z, key_modifiers::left_control);
    REQUIRE(*input.text == "hello world");
    press_key(fixture.view, key_code::z, key_modifiers::left_control);
    REQUIRE(input.text->empty());

    for (const char letter : std::string("ab"))
    {
        type_text(fixture.view, std::string(1, letter));
    }
    press_key(fixture.view, key_code::left);
    type_text(fixture.view, "x");
    REQUIRE(*input.text == "axb");
    press_key(fixture.view, key_code::z, key_modifiers::left_control);
    REQUIRE(*input.text == "ab");

    input.text = "hello world";
    input.select(6, 11);
    type_text(fixture.view, "X");
    type_text(fixture.view, "Y");
    press_key(fixture.view, key_code::z, key_modifiers::left_control);
    REQUIRE(*input.text == "hello world");
    REQUIRE(*input.selected_text == "world");
}

TEMPLATE_TEST_CASE("Editor undo grouping after a caret round trip and redo",
                   "[text]", text_input, text_edit)
{
    runtime host_runtime;
    scene view{400, 100};
    auto editor = view.content_item()->add<TestType>();
    editor->focus = true;
    type_text(view, "a");
    type_text(view, "b");
    press_key(view, key_code::left);
    press_key(view, key_code::right);
    type_text(view, "c");
    editor->undo();
    constexpr bool single_line = std::is_same_v<TestType, text_input>;
    REQUIRE(*editor->text == (single_line ? "ab" : ""));
    editor->redo();
    REQUIRE(*editor->text == "abc");
    type_text(view, "d");
    editor->undo();
    REQUIRE(*editor->text == (single_line ? "abc" : ""));
}

TEST_CASE(
    "Text input distinguishes blocked and completed cursor moves for undo")
{
    editing_fixture fixture;
    auto& input = *fixture.input;
    type_text(fixture.view, "a");
    press_key(fixture.view, key_code::right);
    type_text(fixture.view, "b");
    input.undo();
    REQUIRE(input.text->empty());

    input.text = "abcd";
    press_key(fixture.view, key_code::backspace);
    input.cursor_position = 2;
    input.cursor_position = 3;
    press_key(fixture.view, key_code::backspace);
    input.undo();
    REQUIRE(*input.text == "abc");
}

TEST_CASE("text input leaves navigation keys with Alt or Meta to its parents")
{
    // Like QQuickTextInput, whose key sequences for cursor movement have no
    // Alt or Meta variant on Linux and Windows.
    editing_fixture fixture;
    auto& input = *fixture.input;
    input.text = "alpha beta gamma";
    for (auto modifiers : {key_modifiers::left_alt, key_modifiers::left_meta,
                           key_modifiers::left_alt | key_modifiers::left_shift})
    {
        for (auto key :
             {key_code::left, key_code::right, key_code::home, key_code::end})
        {
            input.cursor_position = 8;
            REQUIRE_FALSE(press_key(fixture.view, key, modifiers));
            REQUIRE(input.cursor_position == 8);
            REQUIRE(input.selection_start == input.selection_end);
        }
    }
}
