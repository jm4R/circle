#include <circle/column.hpp>
#include <circle/controls/dialog_button_box.hpp>
#include <circle/controls/group_box.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/menu_bar.hpp>
#include <circle/controls/menu_separator.hpp>
#include <circle/controls/pane.hpp>
#include <circle/controls/scroll_area.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/controls/text_area.hpp>
#include <circle/controls/tool_bar.hpp>
#include <circle/declarative.hpp>
#include <circle/rectangle.hpp>
#include <circle/repeater.hpp>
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
    CHECK(*all->context->menu_item_at(2)->text == "Sort");
    REQUIRE(all->context->menu_at(2));
    CHECK(*all->context->menu_at(2)->count == 1);
}

TEMPLATE_TEST_CASE("add puts children into the content", "[containers]",
                   group_box, pane, frame, tool_bar)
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

TEMPLATE_TEST_CASE("The type of the pointer does not change where children go",
                   "[containers]", group_box, pane, frame, tool_bar)
{
    runtime host;
    trackable<TestType> box;
    item_ptr base = box;
    auto first = base->add<rectangle>();
    auto outside = make_ptr<rectangle>();
    base->add(outside);
    auto between = make_ptr<rectangle>();
    base->insert_after(first, between);
    auto front = make_ptr<rectangle>();
    base->insert(front, 0);
    const std::vector<item_ptr> expected{front, first, between, outside};
    CHECK(&base->child_host() == box->content_item().get());
    CHECK(box->content_item()->children() == expected);
    CHECK(box->children().size() == 1);

    auto context = base->add<menu>();
    CHECK(context->parent() == box->content_item());
}

TEST_CASE("scroll_area attaches an editor added through an item_ptr",
          "[containers]")
{
    runtime host;
    const auto attached = [](auto add) {
        trackable<scroll_area> area;
        area->width = area->height = 100;
        item_ptr base = area;
        auto owner = add(*base);
        CHECK(area->flickable_item()->children().size() == 1);
        return *area->content_width >= 100;
    };
    CHECK(attached([](item& area) {
        area.add<text_area>();
        return ptr<item>{};
    }));
    CHECK(attached([](item& area) {
        ptr<item> editor = make_ptr<text_area>();
        area.add(editor);
        return editor;
    }));
    CHECK(attached([](item& area) {
        ptr<item> editor = make_ptr<text_area>();
        area.insert_after({}, editor);
        return editor;
    }));
}

TEST_CASE("Containers take content through an item_ptr", "[containers]")
{
    runtime host;
    trackable<tab_bar> tabs;
    item_ptr base = tabs;
    auto first = base->add<tab_button>();
    auto last = make_ptr<tab_button>();
    base->add(last);
    auto middle = make_ptr<tab_button>();
    base->insert(middle, 1);
    auto second = make_ptr<tab_button>();
    base->insert_after(first, second);
    base->add<timer>();
    REQUIRE(*tabs->count == 4);
    CHECK(tabs->item_at(0) == first);
    CHECK(tabs->item_at(1).get() == second.get());
    CHECK(tabs->item_at(2).get() == middle.get());
    CHECK(tabs->item_at(3).get() == last.get());
    CHECK(tabs->take_item(0).get() == first.get());

    trackable<menu_bar> bar;
    base = bar;
    auto file = base->add<menu>();
    file->title = "File";
    REQUIRE(*bar->count == 1);
    CHECK(bar->menu_at(0) == file);
}

TEST_CASE("A menu takes rows through a popup pointer", "[containers]")
{
    runtime host;
    trackable<menu> context;
    tracking_ptr<popup> base = context;
    auto first = base->add<menu_item>();
    auto last = make_ptr<menu_item>();
    base->add(last);
    auto middle = make_ptr<menu_item>();
    base->insert_after(first, middle);
    auto sub = base->add<menu>();
    REQUIRE(*context->count == 4);
    CHECK(context->item_at(0) == first);
    CHECK(context->item_at(1).get() == middle.get());
    CHECK(context->item_at(2).get() == last.get());
    CHECK(context->menu_at(3) == sub);
}

TEST_CASE("A repeater is no content wherever it is added", "[containers]")
{
    runtime host;
    trackable<vector_model<std::string>> model{
        std::vector<std::string>{"a", "b"}};
    const auto fill = [&](repeater<std::string>& rows, auto target) {
        rows.set_target(target);
        rows.set_delegate<tab_button>(
            [](tab_button& tab, property<int>&, property<std::string>& text) {
                tab.text = BIND_EQ(text);
            });
        rows.set_model(model);
    };
    trackable<tab_bar> tabs;
    auto last = tabs->add_item<tab_button>();
    last->text = "z";
    item_ptr base = tabs;
    auto rows = make_ptr<repeater<std::string>>();
    base->insert(rows, 0);
    CHECK(*tabs->count == 1);
    fill(*rows, base);
    REQUIRE(*tabs->count == 3);
    CHECK(tabs->item_at(2) == last);

    trackable<menu> context;
    auto entries = make_ptr<repeater<std::string>>();
    context->add(entries);
    CHECK(*context->count == 0);
}

namespace {

struct framed : item
{
    framed() { body = add_internal<rectangle>(); }
    item& child_host() override { return *body; }
    tracking_ptr<rectangle> body;
};

COMPONENT(item, framed_user)
{
    DECLARE(framed, box);
    DECLARE(rectangle, inner);
    BODY(framed_user)
    {
        CHILD(framed, box)
        {
            CHILD(rectangle, inner)
            {
                obj.width = BIND_EQ(parent->width);
            }
            CHILD(rectangle, other)
            {
            }
        }
    }
};

} // namespace

TEST_CASE("A component can choose where its children go", "[containers]")
{
    runtime host;
    trackable<framed_user> user;
    user->box->body->width = 40;
    CHECK(user->box->children().size() == 1);
    CHECK(user->box->body->children().size() == 2);
    CHECK(*user->inner->width == 40);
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
    CHECK(*context->menu_item_at(1)->text == "Last");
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

namespace {

using names = vector_model<std::string>;

COMPONENT(item, repeated)
{
    trackable<names> first_rows{std::vector<std::string>{"a", "b", "c"}};
    trackable<names> second_rows{std::vector<std::string>{"x"}};
    DECLARE(tab_bar, tabs);
    DECLARE(dialog_button_box, buttons);
    DECLARE(menu_bar, menus);
    DECLARE(menu, context);
    DECLARE(scroll_area, scroll);

    BODY(repeated)
    {
        CHILD(tab_bar, tabs)
        {
            CHILD(tab_button, begin)
            {
                obj.text = "begin";
            }
            CHILDREN(root->first_rows, tab_button)
            {
                obj.text = BIND_EQ(model);
            };
            CHILDREN(root->second_rows, tab_button)
            {
                obj.text = BIND_EQ(model);
            };
            CHILD(tab_button, end)
            {
                obj.text = "end";
            }
        }
        CHILD(dialog_button_box, buttons)
        {
            CHILDREN(root->first_rows, button)
            {
                obj.text = BIND_EQ(model);
            };
        }
        CHILD(menu_bar, menus)
        {
            CHILDREN(root->first_rows, menu_bar_item)
            {
                obj.text = BIND_EQ(model);
            };
        }
        CHILD(menu, context)
        {
            CHILD(menu_item, begin)
            {
                obj.text = "begin";
            }
            CHILDREN(root->first_rows, menu_item)
            {
                obj.text = BIND_EQ(model);
            };
            CHILD(menu_separator, line)
            {
            }
            CHILDREN(root->second_rows, menu_item)
            {
                obj.text = BIND_EQ(model);
            };
            CHILD(menu_item, end)
            {
                obj.text = "end";
            }
        }
        CHILD(scroll_area, scroll)
        {
            CHILD(column, list)
            {
                CHILDREN(root->first_rows, rectangle)
                {
                    obj.width = 10;
                    obj.height = 20;
                };
            }
        }
    }
};

template <typename Container>
std::string texts(const Container& container)
{
    std::string result;
    for (int index = 0; index < *container.count; ++index)
    {
        const auto* button =
            dynamic_cast<abstract_button*>(container.item_at(index).get());
        result += (index ? " " : "") + (button ? *button->text : "-");
    }
    return result;
}

} // namespace

TEST_CASE("CHILDREN keeps its place in containers and menus", "[containers]")
{
    runtime host;
    scene view{600, 400};
    auto all = view.content_item()->add<repeated>();
    const auto expect = [&](const std::string& first,
                            const std::string& second) {
        const auto rows = first + (second.empty() ? "" : " " + second);
        CHECK(texts(*all->tabs) ==
              "begin" + (rows.empty() ? "" : " " + rows) + " end");
        CHECK(texts(*all->buttons) == first);
        CHECK(texts(*all->menus) == first);
        CHECK(texts(*all->context) ==
              "begin" + (first.empty() ? "" : " " + first) + " -" +
                  (second.empty() ? "" : " " + second) + " end");
    };
    expect("a b c", "x");
    all->first_rows->insert(1, "n");
    expect("a n b c", "x");
    all->first_rows->remove(0);
    all->first_rows->append("d");
    expect("n b c d", "x");
    all->second_rows->clear();
    expect("n b c d", "");
    all->second_rows->append("y");
    all->second_rows->insert(0, "w");
    expect("n b c d", "w y");
    all->first_rows->clear();
    all->first_rows->append("z");
    expect("z", "w y");
    all->first_rows->set(0, "q");
    expect("q", "w y");

    view.content_item()->polish_tree();
    CHECK(*all->scroll->content_height == 20);
}

TEST_CASE("Moved and inserted tabs keep repeated tabs in place", "[containers]")
{
    runtime host;
    scene view{600, 400};
    auto all = view.content_item()->add<repeated>();
    auto extra = make_ptr<tab_button>();
    extra->text = "extra";
    all->tabs->insert_item(0, extra);
    all->tabs->move_item(1, 0);
    CHECK(texts(*all->tabs) == "begin extra a b c x end");
    all->first_rows->insert(0, "n");
    CHECK(texts(*all->tabs) == "begin extra n a b c x end");
}

TEST_CASE("repeater fills a menu it gets as its target", "[containers]")
{
    runtime host;
    trackable<menu> context;
    trackable<names> model{std::vector<std::string>{"a", "b"}};
    auto rows = context->add<repeater<std::string>>();
    CHECK(*context->count == 0);
    rows->set_target(item::tracking_from(context.operator->()));
    rows->set_delegate<menu_item>(
        [](menu_item& row, property<int>&, property<std::string>& text) {
            row.text = BIND_EQ(text);
        });
    rows->set_model(model);
    CHECK(texts(*context) == "a b");
}

// Measured with Qt 6.10.3.
TEST_CASE("menu_separator is a row that input skips", "[containers]")
{
    runtime host;
    scene view{400, 400};
    auto context = view.content_item()->add<menu>();
    context->add<menu_separator>();
    auto a = context->add_item("A");
    auto middle = context->add<menu_separator>();
    auto b = context->add_item("B");
    context->add<menu_separator>();
    CHECK(*context->count == 5);
    CHECK(context->item_at(2) == middle);
    CHECK_FALSE(context->menu_item_at(2));
    CHECK_FALSE(context->menu_at(2));
    CHECK(*middle->height == 13);
    CHECK(*middle->width == *context->available_width);
    CHECK(*middle->y == *a->y + *a->height);
    CHECK(*b->y == *middle->y + 13);
    CHECK(*context->height == *a->height + *b->height + 3 * 13);

    context->open();
    std::string visited;
    const auto press = [&](key_code key) {
        key_event event;
        event.type = key_event_type::press;
        event.key = key;
        view.send_key_event(event);
        visited += std::to_string(*context->current_index);
    };
    for (int index = 0; index < 3; ++index)
    {
        press(key_code::down);
    }
    for (int index = 0; index < 3; ++index)
    {
        press(key_code::up);
    }
    CHECK(visited == "133111");

    const auto [x, y] = middle->map_to_scene(20, 6);
    pointer_event pointer;
    pointer.id = 1;
    pointer.position = {x, y};
    view.send_pointer_event(pointer);
    CHECK(*context->current_index == 1);
    pointer.type = pointer_event_type::press;
    pointer.button = mouse_button::left;
    pointer.buttons = mouse_buttons::left;
    view.send_pointer_event(pointer);
    pointer.type = pointer_event_type::release;
    pointer.buttons = mouse_buttons::none;
    view.send_pointer_event(pointer);
    CHECK(context->visible);
}

TEST_CASE("A menu holds any item", "[containers]")
{
    runtime host;
    scene view{400, 400};
    auto context = view.content_item()->add<menu>();
    context->add_item("A");
    auto box = context->add<rectangle>();
    box->implicit_width = 300;
    box->implicit_height = 30;
    auto fixed = context->add<rectangle>();
    fixed->width = 50;
    fixed->height = 10;
    auto last = context->add_item("B");
    CHECK(*box->width == 200);
    CHECK(*fixed->width == 50);
    CHECK(*last->y == *box->y + 40);
    CHECK(*context->width == 200);
}
