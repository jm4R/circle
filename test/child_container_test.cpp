#include <circle/controls/dialog_button_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/menu_bar.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/declarative.hpp>
#include <circle/rectangle.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <catch2/catch.hpp>

#include <string>
#include <vector>

using namespace circle;

namespace {

COMPONENT(item, containers)
{
    DECLARE(scroll_area, scroll);
    DECLARE(scroll_area, editor_scroll);
    DECLARE(group_box, group);
    DECLARE(tool_bar, tools);
    DECLARE(tab_bar, tabs);
    DECLARE(dialog_button_box, buttons);
    DECLARE(menu_bar, menus);
    DECLARE(menu, context);
    // Declared here to be used before their CHILD blocks.
    DECLARE(rectangle, scrolled);
    DECLARE(tab_button, second_tab);
    DECLARE(menu_item, copy);
    DECLARE(menu, view_menu);

    BODY(containers)
    {
        CHILD(scroll_area, scroll)
        {
            obj.width = obj.height = 100;
            CHILD(rectangle, scrolled)
            {
                obj.width = parent->width;
                obj.height = 400;
            }
        }
        CHILD(scroll_area, editor_scroll)
        {
            obj.width = obj.height = 100;
            CHILD(text_area, editor)
            {
                obj.text = "a\nb\nc\nd\ne\nf\ng\nh";
            }
        }
        CHILD(group_box, group)
        {
            CHILD(rectangle, content)
            {
                obj.implicit_width = 300;
                obj.implicit_height = 50;
            }
            CHILD(timer, ticks)
            {
                obj.interval = 1000;
            }
        }
        CHILD(tool_bar, tools)
        {
            CHILD(rectangle, content)
            {
                obj.implicit_width = 70;
            }
        }
        CHILD(tab_bar, tabs)
        {
            CHILD(tab_button, first)
            {
                obj.text = "First";
            }
            CHILD(tab_button, second_tab)
            {
                obj.text = "Second";
            }
        }
        CHILD(dialog_button_box, buttons)
        {
            CHILD(button, apply)
            {
                obj.text = "Apply";
            }
        }
        CHILD(menu_bar, menus)
        {
            CHILD(menu, file)
            {
                obj.title = "File";
                CHILD(menu_item, open)
                {
                    obj.text = "Open";
                }
            }
            CHILD(menu, view_menu)
            {
                obj.title = "View";
            }
        }
        CHILD(menu, context)
        {
            CHILD(menu_item, cut)
            {
                obj.text = "Cut";
            }
            CHILD(menu_item, copy)
            {
                obj.text = "Copy";
            }
            CHILD(menu, sort)
            {
                obj.title = "Sort";
                CHILD(menu_item, name)
                {
                    obj.text = "Name";
                }
            }
        }
    }
};

} // namespace

// Like the default properties of the QML types, measured with Qt 6.10.3.
TEST_CASE("Declared children belong to the content of a container",
          "[containers]")
{
    runtime host;
    scene view{600, 400};
    auto all = view.content_item()->add<containers>();
    view.content_item()->polish_tree();

    CHECK(all->scrolled->parent() == all->scroll->flickable_item());
    CHECK(*all->scrolled->width == 100);
    CHECK(*all->scroll->content_height == 400);
    // An attached text_area is at least as large as the viewport.
    CHECK(*all->editor_scroll->content_width >= 100);
    CHECK(*all->editor_scroll->content_height > 100);

    CHECK(all->group->content_item()->children().size() == 1);
    CHECK(*all->group->implicit_width ==
          300 + 2 * light_theme().horizontal_padding);
    CHECK(all->tools->content_item()->children().size() == 1);
    CHECK(*all->tools->implicit_width == 70);

    CHECK(*all->tabs->count == 2);
    CHECK(all->tabs->tab_at(1).get() == all->second_tab.get());
    CHECK(*all->tabs->current_index == 0);
    CHECK(*all->buttons->count == 1);

    REQUIRE(*all->menus->count == 2);
    CHECK(*all->menus->menu_at(0)->title == "File");
    CHECK(*all->menus->menu_at(0)->count == 1);
    CHECK(all->menus->menu_at(1).get() == all->view_menu.get());

    REQUIRE(*all->context->count == 3);
    CHECK(all->context->item_at(1).get() == all->copy.get());
    CHECK(*all->context->item_at(2)->text == "Sort");
    REQUIRE(all->context->menu_at(2));
    CHECK(*all->context->menu_at(2)->count == 1);
}

TEMPLATE_TEST_CASE("add puts children into the content", "[containers]",
                   group_box, tool_bar)
{
    runtime host;
    trackable<TestType> box;
    auto first = box->template add<rectangle>();
    auto outside = make_ptr<rectangle>();
    box->add(outside);
    auto between = make_ptr<rectangle>();
    box->insert_after(first, between);
    auto front = make_ptr<rectangle>();
    box->insert(front, 0);
    const std::vector<item_ptr> expected{front, first, between, outside};
    CHECK(box->content_item()->children() == expected);
    CHECK(box->children().size() == 1);
}

TEST_CASE("add on a container appends content items", "[containers]")
{
    runtime host;
    trackable<tab_bar> tabs;
    auto first = tabs->add<tab_button>();
    auto last = make_ptr<tab_button>();
    tabs->add(last);
    auto middle = make_ptr<tab_button>();
    tabs->insert_after(first, middle);
    tabs->add<timer>();
    REQUIRE(*tabs->count == 3);
    CHECK(tabs->item_at(0) == first);
    CHECK(tabs->item_at(1).get() == middle.get());
    CHECK(tabs->item_at(2).get() == last.get());
}

TEST_CASE("A menu observes a row added from outside", "[containers]")
{
    runtime host;
    scene view{300, 300};
    auto context = view.content_item()->add<menu>();
    context->add_item("First");
    auto row = make_ptr<menu_item>();
    row->text = "Mine";
    int triggered = 0;
    row->triggered += [&] { ++triggered; };
    context->add(row);
    context->add(row);
    context->add_item("Last");
    REQUIRE(*context->count == 3);
    CHECK(context->item_at(1).get() == row.get());

    context->open();
    context->current_index = 1;
    row->clicked();
    CHECK(triggered == 1);
    context->open();
    context->current_index = 2;
    const auto height = *context->implicit_height;
    row.reset();
    REQUIRE(*context->count == 2);
    CHECK(*context->current_index == 1);
    CHECK(*context->implicit_height < height);
    CHECK(*context->item_at(1)->text == "Last");
}

TEST_CASE("A menu survives rows destroyed after it", "[containers]")
{
    runtime host;
    auto row = make_ptr<menu_item>();
    auto sub = make_ptr<menu>();
    {
        auto context = make_ptr<menu>();
        context->add(row);
        context->add(sub);
        CHECK(*context->count == 2);
    }
    row.reset();
    sub.reset();
}

TEST_CASE("menu_bar owns the menus it creates", "[containers]")
{
    runtime host;
    trackable<menu_bar> bar;
    auto file = bar->add<menu>();
    file->title = "File";
    auto outside = make_ptr<menu>();
    bar->add(outside);
    REQUIRE(*bar->count == 2);
    auto taken = bar->take_menu(0);
    CHECK(taken.get() == file.get());
    CHECK_FALSE(bar->take_menu(0));
    CHECK(outside);
}
