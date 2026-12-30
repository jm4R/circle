#include <circle/controls/password_field.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("text input password echo masks Unicode code points")
{
    trackable<text_input> editor;
    editor->text = "aą🙂";
    editor->echo_mode = text_input::password;

    REQUIRE(editor->text == "aą🙂");
    REQUIRE(editor->display_text == "•••");

    editor->password_character = "*#";
    REQUIRE(editor->display_text == "***");
    editor->echo_mode = text_input::no_echo;
    REQUIRE(editor->display_text->empty());
    editor->echo_mode = text_input::normal;
    REQUIRE(editor->display_text == "aą🙂");
}

TEST_CASE("password field masks by default and can reveal its value")
{
    trackable<password_field> field;
    field->text = "secret";

    REQUIRE(field->echo_mode == text_input::password);
    REQUIRE(field->display_text == "••••••");
    REQUIRE(field->reveal_button()->text == "Show");

    field->reveal_button()->clicked();
    REQUIRE(field->password_visible);
    REQUIRE(field->echo_mode == text_input::normal);
    REQUIRE(field->display_text == "secret");
    REQUIRE(field->reveal_button()->text == "Hide");
}

TEST_CASE("password field reveal action and labels are configurable")
{
    trackable<password_field> field;
    const unit padding_with_button = *field->right_padding;
    REQUIRE(padding_with_button > light_theme().horizontal_padding);
    field->reveal_text = "Reveal";
    REQUIRE(field->reveal_button()->text == "Reveal");

    field->reveal_button_visible = false;
    REQUIRE_FALSE(field->reveal_button()->visible);
    REQUIRE(field->right_padding < padding_with_button);
}
