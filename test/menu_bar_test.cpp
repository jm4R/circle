#include <circle/accessibility.hpp>
#include <circle/controls/button.hpp>
#include <circle/controls/menu_bar.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <catch2/catch.hpp>

#include <SDL3/SDL_keycode.h>

using namespace circle;

namespace {

class probe_menu_bar : public menu_bar
{
public:
    using menu_bar::resolved_theme;
};

struct fixture
{
    fixture()
    {
        bar = view.content_item()->add<menu_bar>();
        file = bar->add_menu("&File");
        file->add_item("New");
        edit = bar->add_menu("&Edit");
        edit->add_item("Cut");
        help = bar->add_menu("&Help");
        help->add_item("About");
        other = view.content_item()->add<button>();
        other->y = 200;
        other->focus_policy = focus_policy::strong_focus;
        bar->width = *bar->implicit_width;
        bar->height = *bar->implicit_height;
        other->force_active_focus();
    }

    tracking_ptr<menu_bar_item> item_at(int index) const
    {
        return static_pointer_cast<menu_bar_item>(bar->item_at(index));
    }

    void pointer(pointer_event_type type, const item& target)
    {
        const auto center =
            target.map_to_scene(*target.width / 2, *target.height / 2);
        pointer_event ev;
        ev.type = type;
        ev.position = {center.first, center.second};
        ev.button = type == pointer_event_type::move ? mouse_button::none
                                                     : mouse_button::left;
        ev.buttons = type == pointer_event_type::press ? mouse_buttons::left
                                                       : mouse_buttons::none;
        view.send_pointer_event(ev);
    }

    void click(const item& target)
    {
        pointer(pointer_event_type::press, target);
        pointer(pointer_event_type::release, target);
    }

    bool key(key_code code, key_modifiers modifiers = key_modifiers::none)
    {
        key_event ev{code, SDL_SCANCODE_UNKNOWN, modifiers};
        ev.type = key_event_type::press;
        view.send_key_event(ev);
        return ev.accepted;
    }

    runtime host_runtime;
    scene view{600, 400};
    tracking_ptr<menu_bar> bar;
    tracking_ptr<menu> file;
    tracking_ptr<menu> edit;
    tracking_ptr<menu> help;
    tracking_ptr<button> other;
};

} // namespace

TEST_CASE("MenuBar has the Basic defaults")
{
    trackable<probe_menu_bar> bar;
    REQUIRE(bar->count == 0);
    REQUIRE(bar->menus->empty());
    REQUIRE(bar->spacing == 0.0f);
    REQUIRE(bar->focus_policy == focus_policy::no_focus);
    REQUIRE(bar->implicit_width == 0.0f);
    REQUIRE(bar->implicit_height == bar->resolved_theme().control_height);

    accessible_description description;
    bar->describe_accessibility(description);
    REQUIRE(description.role == accessible_role::menu_bar);

    trackable<menu_bar_item> bar_item;
    REQUIRE(bar_item->menu->get() == nullptr);
    REQUIRE_FALSE(bar_item->highlighted);
    REQUIRE(bar_item->focus_policy == focus_policy::no_focus);
    REQUIRE(bar_item->icon.width == 24.0f);
    REQUIRE(bar_item->icon.height == 24.0f);
}

TEST_CASE("MenuBar manages menus like QML addMenu, insertMenu, removeMenu and "
          "takeMenu")
{
    trackable<menu_bar> bar;
    auto file = bar->add_menu("&File");
    auto help = bar->add_menu("Help");
    trackable<menu> observed;
    observed->title = "Edit";
    bar->insert_menu(1, observed);

    REQUIRE(bar->count == 3);
    REQUIRE(bar->menu_at(0) == file);
    REQUIRE(bar->menu_at(1).get() == observed.get());
    REQUIRE(bar->menu_at(2) == help);
    REQUIRE(bar->menu_at(3) == nullptr);
    REQUIRE(bar->menus->size() == 3);
    auto edit_item = static_pointer_cast<menu_bar_item>(bar->item_at(1));
    REQUIRE(edit_item->menu->get() == observed.get());
    REQUIRE(edit_item->text == "Edit");
    observed->title = "&Edit";
    REQUIRE(edit_item->text == "&Edit");

    REQUIRE(bar->item_at(0)->x == 0.0f);
    REQUIRE(bar->item_at(1)->x == bar->item_at(0)->implicit_width);
    REQUIRE(bar->implicit_width == *bar->item_at(0)->implicit_width +
                                       *bar->item_at(1)->implicit_width +
                                       *bar->item_at(2)->implicit_width);

    bar->remove_menu(*observed);
    REQUIRE(bar->count == 2);
    REQUIRE(observed->title == "&Edit");

    auto taken = bar->take_menu(0);
    REQUIRE(taken.get() == file.get());
    REQUIRE(bar->count == 1);
    REQUIRE(bar->menu_at(0) == help);

    bar->remove_menu(*help);
    REQUIRE(help == nullptr);
    REQUIRE(bar->count == 0);
    REQUIRE(bar->menus->empty());
}

TEST_CASE("MenuBar item padding follows Basic MenuBarItem")
{
    trackable<menu_bar> bar;
    bar->add_menu("File");
    auto bar_item = bar->item_at(0);
    REQUIRE(bar_item->implicit_height >= light_theme().control_height);
    trackable<menu_bar_item> bare;
    bare->text = "File";
    bare->display = abstract_button::text_only;
    REQUIRE(bare->implicit_width >= 12 + 16);
}

TEST_CASE("MenuBar items keep their implicit height in a lower or taller bar")
{
    trackable<menu_bar> bar;
    bar->add_menu("File");
    bar->add_menu("Edit");
    auto file_item = bar->item_at(0);
    auto edit_item = bar->item_at(1);
    edit_item->implicit_height = *file_item->implicit_height + 10;

    bar->height = 12;
    REQUIRE(*file_item->y == 0.0f);
    REQUIRE(*file_item->height == *file_item->implicit_height);
    REQUIRE(*edit_item->height == *edit_item->implicit_height);

    bar->height = 100;
    REQUIRE(*file_item->height == *file_item->implicit_height);
    REQUIRE(*edit_item->height == *edit_item->implicit_height);
}

TEST_CASE("MenuBar opens a menu below its item on press and toggles it")
{
    fixture f;
    auto file_item = f.item_at(0);
    f.pointer(pointer_event_type::press, *file_item);
    REQUIRE(f.file->visible);
    REQUIRE(file_item->highlighted);
    REQUIRE(f.file->x == 0.0f);
    REQUIRE(f.file->y == file_item->height);
    REQUIRE(f.file->active_focus);
    f.pointer(pointer_event_type::release, *file_item);
    REQUIRE(f.file->visible);

    f.click(*file_item);
    REQUIRE_FALSE(f.file->visible);
    REQUIRE_FALSE(file_item->highlighted);
    REQUIRE(f.other->active_focus);
}

TEST_CASE("MenuBar switches menus by pressing or hovering another item")
{
    fixture f;
    f.click(*f.item_at(0));
    f.click(*f.item_at(1));
    REQUIRE_FALSE(f.file->visible);
    REQUIRE(f.edit->visible);
    REQUIRE(f.item_at(1)->highlighted);
    REQUIRE_FALSE(f.item_at(0)->highlighted);
    REQUIRE(f.edit->parent() == f.item_at(1));
    REQUIRE(f.edit->map_to_scene(0, 0).first ==
            f.item_at(1)->map_to_scene(0, 0).first);

    f.pointer(pointer_event_type::move, *f.item_at(2));
    REQUIRE_FALSE(f.edit->visible);
    REQUIRE(f.help->visible);
    REQUIRE(f.help->active_focus);

    REQUIRE(f.key(key_code::escape));
    REQUIRE_FALSE(f.help->visible);
    REQUIRE(f.other->active_focus);

    // Without an open menu, hovering does not open one.
    f.pointer(pointer_event_type::move, *f.item_at(0));
    REQUIRE_FALSE(f.file->visible);
}

TEST_CASE("MenuBar closes its menu on a press outside the bar")
{
    fixture f;
    f.click(*f.item_at(0));
    f.pointer(pointer_event_type::press, *f.other);
    REQUIRE_FALSE(f.file->visible);
}

TEST_CASE("MenuBar moves between menus with Left and Right, wrapping around")
{
    fixture f;
    f.item_at(1)->enabled = false;
    f.click(*f.item_at(0));
    REQUIRE(f.key(key_code::right));
    REQUIRE_FALSE(f.file->visible);
    REQUIRE(f.help->visible);
    REQUIRE(f.key(key_code::right));
    REQUIRE(f.file->visible);
    REQUIRE(f.key(key_code::left));
    REQUIRE(f.help->visible);

    REQUIRE(f.key(key_code::down));
    REQUIRE(f.help->menu_item_at(0)->focus);
    REQUIRE(f.key(key_code::left));
    REQUIRE(f.file->visible);
    REQUIRE_FALSE(f.help->visible);
}

TEST_CASE("MenuBar opens menus with Alt mnemonics")
{
    fixture f;
    REQUIRE(f.key(key_code::e, key_modifiers::alt));
    REQUIRE(f.edit->visible);
    REQUIRE(f.edit->active_focus);
    REQUIRE(f.item_at(1)->highlighted);
    REQUIRE(f.key(key_code::escape));
    REQUIRE_FALSE(f.edit->visible);
    REQUIRE(f.other->active_focus);
}

TEST_CASE("MenuBar item emits triggered when it opens its menu")
{
    fixture f;
    int triggers = 0;
    f.item_at(0)->triggered.connect([&] { ++triggers; });
    f.click(*f.item_at(0));
    REQUIRE(triggers == 1);
    f.click(*f.item_at(0));
    REQUIRE(triggers == 1);
}

TEST_CASE(
    "MenuBar gives the selected submenu priority over horizontal navigation",
    "[submenu]")
{
    fixture f;
    auto recent = make_ptr<menu>();
    recent->title = "Recent";
    recent->add_item("Document");
    f.file->add_menu(recent);
    f.click(*f.item_at(0));
    REQUIRE(f.file->opened);
    REQUIRE(f.key(key_code::down));
    REQUIRE(f.key(key_code::down));
    REQUIRE(f.key(key_code::right));
    REQUIRE(recent->opened);
    REQUIRE_FALSE(f.edit->visible);

    REQUIRE(f.key(key_code::right));
    REQUIRE_FALSE(recent->visible);
    REQUIRE_FALSE(f.file->visible);
    REQUIRE(f.edit->opened);
}
