#include <catch2/catch.hpp>
#include <circle/controls/dialog.hpp>
#include <circle/runtime.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace circle;

TEST_CASE("Dialog exposes standard buttons and Qt result defaults")
{
    trackable<dialog> value;
    REQUIRE_FALSE(value->modal);
    REQUIRE(value->standard_buttons == dialog::no_button);
    REQUIRE(value->result == dialog::rejected_result);
    REQUIRE_FALSE(value->standard_button(dialog::ok));
    value->standard_buttons = dialog::yes | dialog::no;
    REQUIRE(value->standard_button(dialog::yes)->text == "Yes");
    REQUIRE(value->standard_button(dialog::no)->text == "No");
    REQUIRE((*value->content_item)->width > 0);
}

TEST_CASE("Dialog implicit size follows its header, content and footer")
{
    trackable<dialog> value;
    value->title = "Preferences";
    value->standard_buttons = dialog::ok | dialog::cancel;
    auto content = *value->content_item;
    auto form = content->add<item>();
    form->implicit_width = 500;
    form->implicit_height = 400;
    const auto header = *value->header;
    const auto footer = *value->footer;

    const auto horizontal_padding = *header->x;
    REQUIRE(*value->implicit_width == Approx(500 + 2 * horizontal_padding));
    const auto chrome = *value->implicit_height - 400;
    REQUIRE(chrome > *header->height + *footer->height);
    REQUIRE(*value->width == *value->implicit_width);
    REQUIRE(*content->height == Approx(400));

    form->implicit_width = 20;
    form->implicit_height = 10;
    REQUIRE(*value->implicit_width ==
            Approx(std::max(*header->implicit_width, *footer->implicit_width) +
                   2 * horizontal_padding));
    REQUIRE(*value->implicit_height == Approx(10 + chrome));

    auto custom = make_ptr<item>();
    custom->implicit_width = 700;
    custom->implicit_height = 50;
    value->content_item = item::tracking_from(custom.get());
    REQUIRE(*value->implicit_width == Approx(700 + 2 * horizontal_padding));
    REQUIRE(*value->implicit_height == Approx(50 + chrome));
}

TEST_CASE("Dialog standard button roles publish results and signals")
{
    trackable<dialog> value;
    value->standard_buttons =
        dialog::ok | dialog::cancel | dialog::apply | dialog::discard;
    int accepts = 0, rejects = 0, applies = 0, discards = 0;
    value->accepted += [&] { ++accepts; };
    value->rejected += [&] { ++rejects; };
    value->applied += [&] { ++applies; };
    value->discarded += [&] { ++discards; };
    value->open();
    value->standard_button(dialog::apply)->clicked();
    value->standard_button(dialog::discard)->clicked();
    REQUIRE(value->opened);
    REQUIRE(applies == 1);
    REQUIRE(discards == 1);
    value->standard_button(dialog::ok)->clicked();
    REQUIRE_FALSE(value->opened);
    REQUIRE(value->result == dialog::accepted_result);
    REQUIRE(accepts == 1);
    value->open();
    value->standard_button(dialog::cancel)->clicked();
    REQUIRE(value->result == dialog::rejected_result);
    REQUIRE(rejects == 1);
    value->done(42);
    REQUIRE(value->result == 42);
    REQUIRE(accepts == 1);
    REQUIRE(rejects == 1);
}

TEST_CASE("Dialog emits accepted or rejected while open and before closed")
{
    trackable<dialog> value;
    value->standard_buttons = dialog::ok | dialog::cancel;
    std::vector<std::string> events;
    value->accepted += [&] {
        events.push_back(std::string("accepted:") +
                         (value->opened ? "open" : "shut"));
    };
    value->rejected += [&] {
        events.push_back(std::string("rejected:") +
                         (value->opened ? "open" : "shut"));
    };
    value->closed += [&] { events.push_back("closed"); };
    value->open();
    value->standard_button(dialog::ok)->clicked();
    value->open();
    value->reject();
    REQUIRE(events == std::vector<std::string>{"accepted:open", "closed",
                                               "rejected:open", "closed"});
    REQUIRE_FALSE(value->opened);
}

TEST_CASE("Dialog replaces its button box without retaining old actions")
{
    trackable<dialog> value;
    auto box = make_ptr<dialog_button_box>();
    box->standard_buttons = dialog_button_box::yes | dialog_button_box::no;
    auto old = *value->footer;
    value->footer = item::tracking_from(box.get());
    REQUIRE_FALSE(old->parent());
    value->open();
    box->standard_button(dialog_button_box::yes)->clicked();
    REQUIRE(value->result == dialog::accepted_result);
}

TEST_CASE("Dialog detaches and can restore each default part")
{
    auto part =
        GENERATE(&dialog::header, &dialog::footer, &dialog::content_item);
    auto value = make_ptr<dialog>();
    auto custom = make_ptr<item>();
    auto& property = (*value).*part;
    auto original = *property;
    property = item::tracking_from(custom.get());
    REQUIRE(original);
    CHECK_FALSE(original->parent());
    CHECK(detail::popup_of(custom->parent().get()) == value.get());

    property = original;
    CHECK_FALSE(custom->parent());
    CHECK(detail::popup_of(original->parent().get()) == value.get());
    property = item::tracking_from(custom.get());
    value.reset();
    CHECK_FALSE(original);
    CHECK_FALSE(custom->parent());
}

TEST_CASE("DialogButtonBox is a container of standard and custom buttons")
{
    auto box = make_ptr<dialog_button_box>();
    box->width = 400;
    box->standard_buttons = dialog_button_box::cancel | dialog_button_box::ok;
    REQUIRE(*box->count == 2);
    REQUIRE(box->item_at(0) == box->standard_button(dialog_button_box::ok));

    auto custom = make_ptr<button>();
    custom->text = "Retry later";
    custom->attached<dialog_button_box_attached>().button_role =
        dialog_button_box::reset_role;
    box->add_item(custom);
    REQUIRE(*box->count == 3);

    int resets = 0;
    abstract_button* clicked = nullptr;
    box->reset += [&] { ++resets; };
    box->clicked += [&](abstract_button* source) { clicked = source; };
    custom->clicked();
    REQUIRE(resets == 1);
    REQUIRE(clicked == custom.get());

    box->standard_buttons = dialog_button_box::save | dialog_button_box::ok;
    REQUIRE(*box->count == 3);
    REQUIRE(box->item_at(0) == box->standard_button(dialog_button_box::ok));
    REQUIRE(box->item_at(1) == box->standard_button(dialog_button_box::save));
    REQUIRE(box->item_at(2) == custom.get());
    REQUIRE_FALSE(box->standard_button(dialog_button_box::cancel));
    REQUIRE(*box->standard_button(dialog_button_box::ok)->x >
            *box->standard_button(dialog_button_box::save)->x);
}

TEST_CASE("DialogButtonBox narrower than its buttons overflows to the right")
{
    auto box = make_ptr<dialog_button_box>();
    box->standard_buttons = dialog_button_box::ok | dialog_button_box::cancel;
    const auto natural_width = *box->implicit_width;
    box->width = natural_width / 2;
    auto ok = box->standard_button(dialog_button_box::ok);
    auto cancel = box->standard_button(dialog_button_box::cancel);
    const auto leftmost = std::min(*ok->x, *cancel->x);
    const auto rightmost =
        std::max(*ok->x + *ok->width, *cancel->x + *cancel->width);
    REQUIRE(leftmost == 0);
    REQUIRE(rightmost == Approx(natural_width));

    box->width = natural_width + 100;
    REQUIRE(std::min(*ok->x, *cancel->x) == Approx(100));
}

TEST_CASE("DialogButtonBox buttons take the tallest button's height")
{
    runtime host_runtime;
    auto box = make_ptr<dialog_button_box>();
    box->standard_buttons = dialog_button_box::cancel;
    const auto one_line = *box->implicit_height;
    auto save = box->add_item<button>();
    save->text = "Save\nall files";
    auto cancel = box->standard_button(dialog_button_box::cancel);

    // Qt: implicit content height is the tallest button's, and every button
    // gets it.
    REQUIRE(*save->implicit_height > one_line);
    REQUIRE(*box->implicit_height == Approx(*save->implicit_height));
    REQUIRE(*save->height == Approx(*save->implicit_height));
    REQUIRE(*cancel->height == Approx(*save->implicit_height));

    save->text = "Save";
    REQUIRE(*box->implicit_height == Approx(one_line));
    REQUIRE(*cancel->height == Approx(one_line));
}

TEST_CASE("DialogButtonBox emits once when a custom button returns to a box")
{
    trackable<dialog_button_box> east, west;
    auto action = make_ptr<button>();
    action->attached<dialog_button_box_attached>().button_role =
        dialog_button_box::apply_role;
    int east_clicked = 0, east_applied = 0;
    int west_clicked = 0, west_applied = 0;
    east->clicked += [&](abstract_button* source) {
        REQUIRE(source == action.get());
        ++east_clicked;
    };
    west->clicked += [&](abstract_button* source) {
        REQUIRE(source == action.get());
        ++west_clicked;
    };
    east->applied += [&] { ++east_applied; };
    west->applied += [&] { ++west_applied; };

    for (int visits = 1; visits <= 2; ++visits)
    {
        east->add_item(action);
        action->clicked();
        REQUIRE(east_clicked == visits);
        REQUIRE(east_applied == visits);
        REQUIRE(west_applied == visits - 1);
        east->remove_item(action);

        west->add_item(action);
        action->clicked();
        REQUIRE(west_clicked == visits);
        REQUIRE(west_applied == visits);
        REQUIRE(east_applied == visits);
        west->remove_item(action);
    }

    action->clicked();
    REQUIRE(east_clicked == 2);
    REQUIRE(east_applied == 2);
    REQUIRE(west_clicked == 2);
    REQUIRE(west_applied == 2);
}
