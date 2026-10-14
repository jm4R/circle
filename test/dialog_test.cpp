#include <catch2/catch.hpp>
#include <circle/controls/dialog.hpp>

using namespace circle;

TEST_CASE("Dialog exposes standard buttons and Qt result defaults")
{
    dialog value;
    REQUIRE_FALSE(value.modal);
    REQUIRE(value.standard_buttons == dialog::no_button);
    REQUIRE(value.result == dialog::rejected_result);
    REQUIRE_FALSE(value.standard_button(dialog::ok));
    value.standard_buttons = dialog::yes | dialog::no;
    REQUIRE(value.standard_button(dialog::yes)->text == "Yes");
    REQUIRE(value.standard_button(dialog::no)->text == "No");
    REQUIRE((*value.content_item)->width > 0);
}

TEST_CASE("Dialog standard button roles publish results and signals")
{
    dialog value;
    value.standard_buttons =
        dialog::ok | dialog::cancel | dialog::apply | dialog::discard;
    int accepts = 0, rejects = 0, applies = 0, discards = 0;
    value.accepted += [&] { ++accepts; };
    value.rejected += [&] { ++rejects; };
    value.applied += [&] { ++applies; };
    value.discarded += [&] { ++discards; };
    value.open();
    value.standard_button(dialog::apply)->clicked();
    value.standard_button(dialog::discard)->clicked();
    REQUIRE(value.opened);
    REQUIRE(applies == 1);
    REQUIRE(discards == 1);
    value.standard_button(dialog::ok)->clicked();
    REQUIRE_FALSE(value.opened);
    REQUIRE(value.result == dialog::accepted_result);
    REQUIRE(accepts == 1);
    value.open();
    value.standard_button(dialog::cancel)->clicked();
    REQUIRE(value.result == dialog::rejected_result);
    REQUIRE(rejects == 1);
    value.done(42);
    REQUIRE(value.result == 42);
    REQUIRE(accepts == 1);
    REQUIRE(rejects == 1);
}

TEST_CASE("Dialog replaces its button box without retaining old actions")
{
    dialog value;
    auto box = make_ptr<dialog_button_box>();
    box->standard_buttons = dialog_button_box::yes | dialog_button_box::no;
    auto old = *value.footer;
    value.footer = item::tracking_from(box.get());
    REQUIRE_FALSE(old->parent);
    value.open();
    box->standard_button(dialog_button_box::yes)->clicked();
    REQUIRE(value.result == dialog::accepted_result);
}
