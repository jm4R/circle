#include <circle/controls/container.hpp>
#include <circle/controls/tab_bar.hpp>

#include <catch2/catch.hpp>

using namespace circle;

TEST_CASE("Container orders observed and owned items with a current index")
{
    trackable<container> box;
    auto external = make_ptr<item>();
    box->add_item(external);
    REQUIRE(*box->count == 1);
    REQUIRE(*box->current_index == 0);
    REQUIRE(box->current_item->get() == external.get());
    REQUIRE(external->parent() == box.get());

    auto owned = box->add_item<item>();
    auto front = make_ptr<item>();
    box->insert_item(0, front);
    REQUIRE(*box->count == 3);
    REQUIRE(box->item_at(0) == front.get());
    REQUIRE(*box->current_index == 1);
    REQUIRE(box->current_item->get() == external.get());

    box->move_item(1, 2);
    REQUIRE(box->item_at(2) == external.get());
    REQUIRE(*box->current_index == 2);

    box->increment_current_index();
    REQUIRE(*box->current_index == 2);
    box->decrement_current_index();
    REQUIRE(box->current_item->get() == owned.get());

    box->remove_item(owned);
    REQUIRE_FALSE(owned);
    REQUIRE(*box->count == 2);

    box->remove_item(front);
    REQUIRE(front);
    REQUIRE_FALSE(front->parent());
    REQUIRE(*box->count == 1);
    REQUIRE(box->current_item->get() == external.get());

    external = {};
    REQUIRE(*box->count == 0);
    REQUIRE(*box->current_index == -1);
    REQUIRE_FALSE(*box->current_item);
}

TEST_CASE("Taking an owned item returns its ownership")
{
    trackable<container> box;
    auto created = box->add_item<item>();
    box->current_index = 5;
    REQUIRE(*box->current_index == 0);

    auto taken = box->take_item(0);
    REQUIRE(taken.get() == created.get());
    REQUIRE(created);
    REQUIRE_FALSE(created->parent());
    REQUIRE(*box->count == 0);
    taken = {};
    REQUIRE_FALSE(created);

    auto external = make_ptr<item>();
    box->add_item(external);
    REQUIRE_FALSE(box->take_item(0));
    REQUIRE(external);
}

TEST_CASE("TabBar is a container of tab buttons")
{
    trackable<tab_bar> bar;
    auto first = bar->add_tab("One");
    auto custom = make_ptr<tab_button>();
    custom->text = "Two";
    bar->add_item(custom);
    REQUIRE(*bar->count == 2);
    REQUIRE(bar->tab_at(1) == custom.get());
    REQUIRE(*first->checked);

    int activated = -1;
    bar->activated += [&](int index) { activated = index; };
    custom->clicked();
    REQUIRE(*bar->current_index == 1);
    REQUIRE(activated == 1);
    REQUIRE(*custom->checked);
    REQUIRE_FALSE(*first->checked);

    bar->move_item(1, 0);
    REQUIRE(*bar->current_index == 0);
    REQUIRE(custom->x == 0);
    REQUIRE(first->x > 0);

    auto taken = make_ptr<tab_button>();
    bar->add_item(taken);
    bar->remove_item(taken);
    taken->clicked();
    REQUIRE(*bar->current_index == 0);
}

TEST_CASE(
    "Container keeps an explicit empty selection until a tab is activated")
{
    trackable<tab_bar> bar;
    auto first = bar->add_tab("Riverbank");
    auto second = bar->add_tab("Quarry");
    REQUIRE(*bar->current_item == first);
    second->clicked();
    REQUIRE(*bar->current_item == second);

    bar->current_index = -1;
    REQUIRE(*bar->current_index == -1);
    REQUIRE_FALSE(*bar->current_item);

    auto arriving = bar->add_tab("Estuary");
    bar->move_item(2, 0);
    bar->remove_item(first);
    REQUIRE(*bar->count == 2);
    REQUIRE(*bar->current_index == -1);
    REQUIRE_FALSE(*bar->current_item);

    arriving->clicked();
    REQUIRE(*bar->current_index == 0);
    REQUIRE(*bar->current_item == arriving);
}

TEST_CASE("Removing the current item selects the previous one like QML")
{
    trackable<tab_bar> bar;
    std::vector<tracking_ptr<tab_button>> tabs;
    for (const char* name : {"a", "b", "c", "d"})
    {
        tabs.push_back(bar->add_tab(name));
    }
    bar->current_index = 1;
    bar->remove_item(tabs[1]);
    REQUIRE(*bar->current_index == 0);
    REQUIRE(bar->current_item->get() == tabs[0].get());
    REQUIRE(*tabs[0]->checked);

    bar->remove_item(tabs[0]);
    REQUIRE(*bar->current_index == 0);
    REQUIRE(bar->current_item->get() == tabs[2].get());

    bar->current_index = 1;
    bar->remove_item(tabs[3]);
    REQUIRE(*bar->current_index == 0);
    REQUIRE(bar->current_item->get() == tabs[2].get());

    bar->remove_item(tabs[2]);
    REQUIRE(*bar->current_index == -1);
}

TEST_CASE("Container distinguishes expired entries during nested destruction")
{
    trackable<container> box;
    auto outer = make_ptr<item>();
    auto middle = make_ptr<item>();
    auto inner = make_ptr<item>();
    outer.before_destroyed().connect([&] {
        inner.reset();
        CHECK(*box->count == 2);
        CHECK(box->item_at(1) == middle);
    });
    box->add_item(outer);
    box->add_item(middle);
    box->add_item(inner);
    outer.reset();
    CHECK(*box->count == 1);
    CHECK(box->item_at(0) == middle);
}

TEST_CASE("Container publishes the loss of its last current item once")
{
    trackable<container> box;
    auto child = make_ptr<item>();
    box->add_item(child);
    int changes = 0;
    box->current_item.value_changed().connect([&] { ++changes; });
    property<bool> selected =
        make_binding([](const item_ptr& current) { return bool(current); },
                     box->current_item);
    REQUIRE(*selected);

    child.reset();
    CHECK_FALSE(*box->current_item);
    CHECK(changes == 1);
    CHECK_FALSE(*selected);
}
