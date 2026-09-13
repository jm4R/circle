#include <circle/controls/password_field.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("text edit password echo masks Unicode code points")
{
    text_edit editor;
    editor.value = "aą🙂";
    editor.echo_mode = text_edit::password_echo;

    REQUIRE(editor.value == "aą🙂");
    REQUIRE(editor.display_text() == "•••");

    editor.password_character = "*";
    REQUIRE(editor.display_text() == "***");
    editor.echo_mode = text_edit::normal_echo;
    REQUIRE(editor.display_text() == "aą🙂");
}

TEST_CASE("password field masks by default and can reveal its value")
{
    password_field field;
    field.text = "secret";

    REQUIRE(field.editor()->echo_mode == text_edit::password_echo);
    REQUIRE(field.editor()->display_text() == "••••••");
    REQUIRE(field.reveal_button()->text == "Show");

    field.reveal_button()->clicked();
    REQUIRE(field.password_visible);
    REQUIRE(field.editor()->echo_mode == text_edit::normal_echo);
    REQUIRE(field.editor()->display_text() == "secret");
    REQUIRE(field.reveal_button()->text == "Hide");
}

TEST_CASE("password field reveal action and labels are configurable")
{
    password_field field;
    const unit width_with_button = *field.editor()->width;
    field.reveal_text = "Reveal";
    REQUIRE(field.reveal_button()->text == "Reveal");

    field.reveal_button_visible = false;
    REQUIRE_FALSE(field.reveal_button()->visible);
    REQUIRE(field.editor()->width > width_with_button);
}
