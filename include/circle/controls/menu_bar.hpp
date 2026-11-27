#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/container.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/menu_bar_item.hpp>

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
private:
    property<std::vector<tracking_ptr<menu>>> menus_;

public: /*properties*/
    const read_only_property<std::vector<tracking_ptr<menu>>> menus{menus_};
    property<unit> spacing{0};

public:
    menu_bar();
    ~menu_bar() override;
    void describe_accessibility(
        accessible_description& description) const override;

    tracking_ptr<menu> add_menu(std::string title);
    void add_menu(tracking_ptr<menu> value);
    void insert_menu(int index, tracking_ptr<menu> value);
    void remove_menu(const menu& value);
    ptr<menu> take_menu(int index);
    tracking_ptr<menu> menu_at(int index) const;

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void content_added(item& content) override;
    void content_changed() override;

private:
    void relayout();
    void update_menus();
    void open_neighbour_of(const menu_bar_item& current, int direction);
    void close_menus_except(const menu_bar_item& opening);
    bool has_open_menu() const;
    void release_menu(const menu* value);

    std::vector<ptr<menu>> owned_menus_;
};

} // namespace circle
