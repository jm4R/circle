#include <circle/controls/tab_bar.hpp>
#include <circle/reactive/bind.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

TEST_CASE("tab bar selects its first tab and synchronizes checks")
{
    trackable<tab_bar> bar;
    auto first = bar->add_tab("General");
    auto second = bar->add_tab("Advanced");

    REQUIRE(*bar->count == 2);
    REQUIRE(bar->current_index == 0);
    REQUIRE(first->checked);
    REQUIRE_FALSE(second->checked);
    REQUIRE(second->x >= first->width);

    bar->current_index = 1;
    REQUIRE_FALSE(first->checked);
    REQUIRE(second->checked);
}

TEST_CASE("checking a tab selects it and keeps its binding")
{
    property<bool> selected{false};
    trackable<tab_bar> bar;
    auto first = bar->add_tab("First");
    auto second = bar->add_tab("Second");
    int activations{};
    bar->activated += [&](int) { ++activations; };
    second->checked = BIND_EQ(selected);
    selected = true;
    REQUIRE(*bar->current_index == 1);
    REQUIRE(*bar->current_item == second);
    REQUIRE_FALSE(first->checked);

    bar->move_item(1, 0);
    first->checked = true;
    REQUIRE(*bar->current_index == 1);
    REQUIRE_FALSE(second->checked);
    selected = false;
    selected = true;
    REQUIRE(*bar->current_index == 0);
    REQUIRE(*bar->current_item == second);
    REQUIRE(activations == 0);

    selected = false;
    REQUIRE(*bar->current_item == second);
    auto owner = bar->take_item(0);
    selected = true;
    REQUIRE(second->checked);
    REQUIRE(*bar->current_item == first);
}

TEST_CASE("standalone tab buttons respect auto exclusivity")
{
    auto parent = make_ptr<item>();
    auto first = parent->add<tab_button>();
    auto second = parent->add<tab_button>();
    REQUIRE(first->auto_exclusive);
    first->checked = true;
    second->checked = true;
    REQUIRE_FALSE(first->checked);
    second->activate_mnemonic();
    REQUIRE(second->checked);
    second->auto_exclusive = false;
    second->activate_mnemonic();
    REQUIRE_FALSE(second->checked);
}

TEST_CASE("tab activation publishes selected index")
{
    trackable<tab_bar> bar;
    bar->add_tab("One");
    auto second = bar->add_tab("Two");
    int activated = -1;
    bar->activated += [&](int index) { activated = index; };

    second->clicked();
    REQUIRE(bar->current_index == 1);
    REQUIRE(activated == 1);
}

TEST_CASE("tab keyboard navigation wraps and skips disabled tabs")
{
    trackable<tab_bar> bar;
    auto first = bar->add_tab("One");
    auto disabled = bar->add_tab("Two");
    auto third = bar->add_tab("Three");
    disabled->enabled = false;
    first->focus = true;

    key_event right{key_code::right, SDL_SCANCODE_RIGHT, key_modifiers::none,
                    false, false};
    bar->key_pressed(right);
    REQUIRE(bar->current_index == 2);
    REQUIRE(third->focus);

    bar->key_pressed(right);
    REQUIRE(bar->current_index == 0);
    REQUIRE(first->focus);
}

TEST_CASE("tab bar repairs invalid indices")
{
    trackable<tab_bar> bar;
    bar->add_tab("One");
    bar->add_tab("Two");
    bar->current_index = 99;
    REQUIRE(bar->current_index == 1);
    bar->current_index = -4;
    REQUIRE(bar->current_index == 0);
}

TEST_CASE("tab navigation and reordering preserve the current index binding")
{
    property<int> dispatched_slot{1};
    trackable<tab_bar> bar;
    auto first = bar->add_tab("One");
    auto second = bar->add_tab("Two");
    auto third = bar->add_tab("Three");
    bar->current_index = BIND_EQ(dispatched_slot);
    REQUIRE(bar->current_item->get() == second.get());

    SECTION("activating a tab")
    {
        third->clicked();
        REQUIRE(bar->current_item->get() == third.get());
    }
    SECTION("using arrow keys")
    {
        key_event right{key_code::right, SDL_SCANCODE_RIGHT,
                        key_modifiers::none, false, false};
        bar->key_pressed(right);
        REQUIRE(bar->current_item->get() == third.get());
    }
    SECTION("moving the current tab")
    {
        bar->move_item(1, 0);
        REQUIRE(bar->current_index == 0);
        REQUIRE(bar->current_item->get() == second.get());
    }
    SECTION("incrementing the current index")
    {
        bar->increment_current_index();
        REQUIRE(bar->current_item->get() == third.get());
    }
    SECTION("decrementing the current index")
    {
        bar->decrement_current_index();
        REQUIRE(bar->current_item->get() == first.get());
    }

    dispatched_slot = bar->current_index == 2 ? 0 : 2;
    REQUIRE(bar->current_index == *dispatched_slot);
    REQUIRE(bar->current_item->get() == bar->item_at(*dispatched_slot).get());
}

TEST_CASE("tab bar shares its width equally and keeps explicit tab widths")
{
    trackable<tab_bar> bar;
    bar->spacing = 0;
    auto first = bar->add_tab("A");
    auto second = bar->add_tab("A much longer tab");
    auto third = bar->add_tab("C");
    REQUIRE(*bar->implicit_width ==
            Approx(*first->implicit_width + *second->implicit_width +
                   *third->implicit_width));

    bar->width = 300;
    REQUIRE(*first->width == Approx(100));
    REQUIRE(*second->width == Approx(100));
    REQUIRE(*third->x == Approx(200));

    first->width = 60;
    REQUIRE(*first->width == Approx(60));
    REQUIRE(*second->width == Approx(120));
    REQUIRE(*third->x == Approx(180));

    bar->add_tab("D");
    REQUIRE(*first->width == Approx(60));
    REQUIRE(*second->width == Approx(80));
}

TEST_CASE("tab bar keeps automatic widths when a tab is reinserted")
{
    auto bar = make_ptr<tab_bar>();
    bar->width = 300;
    bar->spacing = 5;
    auto first = bar->add_tab("One");
    auto fixed = bar->add_tab("Fixed");
    fixed->width = 60;
    auto restored = make_ptr<tab_button>();
    restored->text = "A longer restored tab";
    bar->add_item(restored);
    REQUIRE(*restored->width == Approx(115));

    bar->remove_item(restored);
    bar->add_item(restored);
    bar->width = 400;
    REQUIRE(*first->width == Approx(165));
    REQUIRE(*restored->width == Approx(165));
    REQUIRE(*fixed->width == Approx(60));
}

TEST_CASE("tab bar transfers automatic width state with a detached tab")
{
    auto source = make_ptr<tab_bar>();
    source->width = 300;
    auto other = source->add_tab("Other");
    auto tab = source->add_tab("Move me");
    auto owner = source->take_item(1);
    REQUIRE(owner.get() == tab.get());

    auto destination = make_ptr<tab_bar>();
    destination->width = 400;
    auto first = destination->add_tab("First");
    SECTION("automatic width remains automatic")
    {
        destination->add_item(tab);
        REQUIRE(*first->width == Approx(200));
        REQUIRE(*tab->width == Approx(200));
    }
    SECTION("width assigned while detached remains explicit")
    {
        tab->width = 80;
        destination->add_item(tab);
        REQUIRE(*first->width == Approx(320));
        REQUIRE(*tab->width == Approx(80));
    }
}

TEST_CASE("tab bar activates reinserted tabs exactly once")
{
    auto bar = make_ptr<tab_bar>();
    bar->add_tab("First");
    auto tab = make_ptr<tab_button>();
    bar->add_item(tab);
    bar->remove_item(tab);
    bar->add_item(tab);
    int activations{};
    bar->activated += [&](int) { ++activations; };

    tab->clicked();
    REQUIRE(activations == 1);
    REQUIRE(*bar->current_index == 1);

    auto destination = make_ptr<tab_bar>();
    bar->remove_item(tab);
    destination->add_item(tab);
    int destination_activations{};
    destination->activated += [&](int) { ++destination_activations; };
    tab->clicked();
    REQUIRE(activations == 1);
    REQUIRE(destination_activations == 1);
}

TEST_CASE("tab bar takes its height from the tallest tab")
{
    trackable<tab_bar> bar;
    REQUIRE(*bar->implicit_height == 0.0f);
    auto first = bar->add_tab("One line");
    auto second = bar->add_tab("Two\nlines");
    const unit tallest = *second->implicit_height;
    REQUIRE(tallest > *first->implicit_height);
    REQUIRE(*bar->implicit_height == tallest);
    REQUIRE(*first->height == tallest);
    REQUIRE(*second->height == tallest);

    bar->height = 20;
    REQUIRE(*first->height == tallest);

    first->text = "Three\nlines\nnow";
    const unit taller = *first->implicit_height;
    REQUIRE(taller > tallest);
    REQUIRE(*bar->implicit_height == taller);
    REQUIRE(*second->height == taller);
}
