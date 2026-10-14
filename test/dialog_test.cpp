#include <circle/controls/dialog.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("dialog provides modal content and standard actions")
{
    dialog value;

    REQUIRE(value.modal);
    REQUIRE_FALSE(*value.close_policy & popup::close_on_press_outside);
    REQUIRE(value.content_item);
    REQUIRE(value.accept_button());
    REQUIRE(value.reject_button());
    REQUIRE(value.accept_button()->text == "OK");
    REQUIRE(value.reject_button()->text == "Cancel");
    REQUIRE(value.content_item->width > 0);
    REQUIRE(value.content_item->height > 0);
}

TEST_CASE("dialog accept publishes result and closes")
{
    dialog value;
    int accepted = 0;
    int finished = 0;
    dialog::result_t result = dialog::no_result;
    value.accepted += [&] { ++accepted; };
    value.finished += [&](dialog::result_t next) {
        ++finished;
        result = next;
    };

    value.open();
    value.accept_button()->clicked();

    REQUIRE_FALSE(value.opened);
    REQUIRE(value.result == dialog::accepted_result);
    REQUIRE(accepted == 1);
    REQUIRE(finished == 1);
    REQUIRE(result == dialog::accepted_result);
}

TEST_CASE("dialog escape rejects")
{
    dialog value;
    int rejected = 0;
    value.rejected += [&] { ++rejected; };
    value.open();

    key_event escape{key_code::escape, SDL_SCANCODE_ESCAPE, key_modifiers::none,
                     false, false};
    value.key_pressed(escape);

    REQUIRE(escape.accepted);
    REQUIRE_FALSE(value.opened);
    REQUIRE(value.result == dialog::rejected_result);
    REQUIRE(rejected == 1);
}

TEST_CASE("dialog button labels and visibility are configurable")
{
    dialog value;
    value.accept_text = "Save";
    value.reject_text = "Discard";
    value.accept_button_visible = false;

    REQUIRE(value.accept_button()->text == "Save");
    REQUIRE(value.reject_button()->text == "Discard");
    REQUIRE_FALSE(value.accept_button()->visible);
    REQUIRE(value.reject_button()->visible);
}
