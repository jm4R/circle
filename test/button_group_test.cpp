#include <circle/controls/button_group.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/diagnostics.hpp>
#include <circle/reactive/bind.hpp>

#include <catch2/catch.hpp>

#include <vector>

using namespace circle;

namespace {

template <typename T>
class clickable : public T
{
public:
    clickable()
    {
        this->width = 100;
        this->height = 24;
    }

    void click()
    {
        send(pointer_event_type::press);
        send(pointer_event_type::release);
    }

private:
    void send(pointer_event_type type)
    {
        event ev;
        ev.type = event_type::pointer;
        ev.pointer.type = type;
        ev.pointer.position = {5, 5};
        ev.pointer.button = mouse_button::left;
        ev.pointer.buttons = type == pointer_event_type::release
                                 ? mouse_buttons::none
                                 : mouse_buttons::left;
        this->on_event(ev);
    }
};

} // namespace

TEST_CASE("Exclusive button groups span parents and track the checked button")
{
    auto group_owner = make_ptr<button_group>();
    auto& group = *group_owner;
    auto first_parent = make_ptr<item>();
    auto second_parent = make_ptr<item>();
    auto first = make_ptr<clickable<check_box>>();
    auto second = make_ptr<clickable<check_box>>();
    first_parent->add(first);
    second_parent->add(second);
    group.add_button(*first);
    first->attached<button_group_attached>().group =
        tracking_ptr<button_group>{};
    second->attached<button_group_attached>().group =
        tracking_ptr<button_group>{group_owner};
    group.add_button(*first);
    REQUIRE(group.buttons().size() == 2);

    std::vector<abstract_button*> clicked;
    group.clicked +=
        [&](abstract_button& button) { clicked.push_back(&button); };

    first->click();
    REQUIRE(*first->checked);
    REQUIRE(group.checked_button->get() == first.get());
    second->click();
    REQUIRE_FALSE(*first->checked);
    REQUIRE(*second->checked);
    REQUIRE(group.checked_button->get() == second.get());
    REQUIRE(group.check_state == check_state::partially_checked);

    second->click();
    REQUIRE(*second->checked);
    REQUIRE(clicked == std::vector<abstract_button*>{first.get(), second.get(),
                                                     second.get()});

    group.checked_button =
        static_pointer_cast<abstract_button>(item::tracking_from(first.get()));
    REQUIRE(*first->checked);
    REQUIRE_FALSE(*second->checked);
    group.checked_button = tracking_ptr<abstract_button>{};
    REQUIRE_FALSE(*first->checked);
    REQUIRE(group.check_state == check_state::unchecked);
}

TEST_CASE("Exclusive buttons keep the checked bindings of buttons they uncheck")
{
    property<int> source{0};
    property<int> choices[3]{0, 1, 2};
    auto parent = make_ptr<item>();
    auto group = make_ptr<button_group>();
    const bool grouped = GENERATE(false, true);
    auto first = make_ptr<clickable<radio_button>>();
    auto second = make_ptr<clickable<radio_button>>();
    auto third = make_ptr<clickable<radio_button>>();
    clickable<radio_button>* radios[3] = {first.get(), second.get(),
                                          third.get()};
    for (int index = 0; index < 3; ++index)
    {
        radios[index]->checked = BIND((source, s), (choices[index], c), s == c);
        if (grouped)
        {
            group->add_button(*radios[index]);
        }
    }
    parent->add(first);
    parent->add(second);
    parent->add(third);
    REQUIRE(radios[0]->checked);

    radios[1]->click();
    REQUIRE_FALSE(radios[0]->checked);
    REQUIRE(radios[1]->checked);

    source = 2;
    REQUIRE(radios[2]->checked);
    source = 0;
    REQUIRE(radios[0]->checked);
    REQUIRE_FALSE(radios[1]->checked);
    REQUIRE_FALSE(radios[2]->checked);
}

TEST_CASE("Non-exclusive groups report a tristate check state")
{
    auto group_owner = make_ptr<button_group>();
    auto& group = *group_owner;
    group.exclusive = false;
    auto first = make_ptr<clickable<check_box>>();
    auto second = make_ptr<clickable<check_box>>();
    group.add_button(*first);
    group.add_button(*second);

    first->click();
    REQUIRE(group.check_state == check_state::partially_checked);
    second->click();
    REQUIRE(group.check_state == check_state::checked);
    second->click();
    REQUIRE_FALSE(*second->checked);
    REQUIRE(group.check_state == check_state::partially_checked);
}

TEST_CASE("Non-exclusive radio buttons toggle off independently")
{
    auto first = make_ptr<clickable<radio_button>>();
    auto second = make_ptr<clickable<radio_button>>();
    button_group group;
    if (GENERATE(false, true))
    {
        group.exclusive = false;
        group.add_button(*first);
        group.add_button(*second);
    }
    else
    {
        first->auto_exclusive = false;
        second->auto_exclusive = false;
    }
    int first_toggles = 0;
    first->toggled += [&] { ++first_toggles; };

    first->click();
    second->click();
    REQUIRE(first->checked);
    REQUIRE(second->checked);
    first->click();
    REQUIRE_FALSE(first->checked);
    REQUIRE(second->checked);
    REQUIRE(first_toggles == 2);
}

TEST_CASE("Grouped buttons leave groups and auto-exclusive sibling sets")
{
    auto parent = make_ptr<item>();
    auto grouped = make_ptr<clickable<radio_button>>();
    auto sibling = make_ptr<clickable<radio_button>>();
    parent->add(grouped);
    parent->add(sibling);
    {
        auto group_owner = make_ptr<button_group>();
        auto& group = *group_owner;
        group.add_button(*grouped);
        grouped->click();
        sibling->click();
        REQUIRE(*grouped->checked);
        REQUIRE(*sibling->checked);

        auto removed = make_ptr<clickable<radio_button>>();
        group.add_button(*removed);
        removed->checked = true;
        REQUIRE_FALSE(*grouped->checked);
        removed = {};
        REQUIRE(group.buttons().size() == 1);
        REQUIRE_FALSE(*group.checked_button);
    }
    grouped->checked = true;
    REQUIRE_FALSE(*sibling->checked);
}

TEST_CASE("ButtonGroup.group reports non-button owners")
{
    std::vector<diagnostic> messages;
    auto previous = set_diagnostic_handler(
        [&](const diagnostic& value) { messages.push_back(value); });
    auto group_owner = make_ptr<button_group>();
    auto& group = *group_owner;
    auto plain = make_ptr<item>();
    plain->attached<button_group_attached>().group =
        tracking_ptr<button_group>{group_owner};
    set_diagnostic_handler(std::move(previous));
    REQUIRE(messages.size() == 1);
    REQUIRE(group.buttons().empty());
}

TEST_CASE("Non-exclusive groups leave checked button tracking unset")
{
    auto group = make_ptr<button_group>();
    group->exclusive = false;
    auto first = make_ptr<clickable<check_box>>();
    auto second = make_ptr<clickable<check_box>>();
    first->checked = true;
    group->add_button(*first);
    group->add_button(*second);
    REQUIRE_FALSE(*group->checked_button);
    REQUIRE(*group->check_state == check_state::partially_checked);

    second->click();
    REQUIRE_FALSE(*group->checked_button);
    REQUIRE(*group->check_state == check_state::checked);
    first->click();
    REQUIRE_FALSE(*group->checked_button);
    REQUIRE(*group->check_state == check_state::partially_checked);
    first->checked = true;
    REQUIRE_FALSE(*group->checked_button);
    REQUIRE(*group->check_state == check_state::checked);
    first->checked = false;
    second->checked = false;
    REQUIRE_FALSE(*group->checked_button);
    REQUIRE(*group->check_state == check_state::unchecked);
}

TEST_CASE("Removing the checked button from a group unchecks it")
{
    auto first = make_ptr<radio_button>();
    auto second = make_ptr<radio_button>();
    button_group group;
    group.add_button(*first);
    group.add_button(*second);
    first->checked = true;
    REQUIRE(group.checked_button->get() == first.get());

    group.remove_button(*first);
    REQUIRE_FALSE(*first->checked);
    REQUIRE_FALSE(*group.checked_button);
    second->checked = true;
    REQUIRE_FALSE(*first->checked);

    group.remove_button(*first);
    REQUIRE(*second->checked);
}

TEST_CASE("Destroying a checked group member updates the aggregate state once")
{
    trackable<button_group> group;
    auto button = make_ptr<radio_button>();
    group->add_button(*button);
    button->checked = true;
    REQUIRE(*group->check_state == check_state::checked);
    int changes = 0;
    group->buttons_changed.connect([&] { ++changes; });
    button.reset();
    CHECK(changes == 1);
    CHECK(*group->check_state == check_state::unchecked);
    CHECK(group->buttons().empty());
}

TEST_CASE("ButtonGroup publishes the loss of its checked button once")
{
    trackable<button_group> group;
    auto button = make_ptr<radio_button>();
    group->add_button(*button);
    button->checked = true;
    int changes = 0;
    group->checked_button.value_changed().connect([&] { ++changes; });
    property<bool> selected =
        make_binding([](const auto& current) { return bool(current); },
                     group->checked_button);
    REQUIRE(*selected);

    button.reset();
    CHECK_FALSE(*group->checked_button);
    CHECK(changes == 1);
    CHECK_FALSE(*selected);
}
