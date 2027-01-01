#pragma once

#include <circle/export.hpp>

#include <circle/controls/container.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/menu_bar_item.hpp>
#include <circle/reactive/property.hpp>

#include <string>
#include <vector>

namespace circle {

// QML MenuBar: a container of menu_bar_items, one per menu. Like
// container::add_item<T>(), add_menu(title) creates a menu the bar owns;
// add_menu()/insert_menu() of an existing menu only observe it. remove_menu()
// destroys an owned menu, and take_menu() returns its ownership (an empty ptr
// for an observed menu).
class CIRCLE_API menu_bar : public container
{
public: /*properties*/
    readonly_property<std::vector<tracking_ptr<menu>>, menu_bar> menus;
    property<unit> spacing{0};

public:
    menu_bar();
    ~menu_bar() override;
    void describe_accessibility(
        accessible_description& description) const override;

    // Like the default property of a QML MenuBar: a menu gets an item in the
    // bar and is owned by it.
    using child_container = menu_bar;
    using container::add;
    template <typename T>
    tracking_ptr<T> add()
    {
        if constexpr (std::is_base_of_v<menu, T>)
        {
            return static_pointer_cast<T>(add_owned_menu(make_ptr<T>()));
        }
        else
        {
            return container::add<T>();
        }
    }
    void add(tracking_ptr<menu> value) { add_menu(std::move(value)); }

    tracking_ptr<menu> add_menu(std::string title);
    void add_menu(tracking_ptr<menu> value);
    void insert_menu(int index, tracking_ptr<menu> value);
    void remove_menu(const menu& value);
    ptr<menu> take_menu(int index);
    tracking_ptr<menu> menu_at(int index) const;

protected:
    // A menu added through a pointer to another type. The bar observes it, as
    // the item owns it already.
    void object_added(const tracking_ptr<object>& value) override;
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void content_added(item& content) override;
    void content_changed() override;

private:
    tracking_ptr<menu> add_owned_menu(ptr<menu> value);
    void relayout();
    void update_menus();
    void open_neighbour_of(const menu_bar_item& current, int direction);
    void close_menus_except(const menu_bar_item& opening);
    bool has_open_menu() const;
};

} // namespace circle
