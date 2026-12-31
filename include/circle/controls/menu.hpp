#pragma once

#include <circle/export.hpp>

#include <circle/controls/menu_item.hpp>
#include <circle/controls/popup.hpp>
#include <circle/flickable.hpp>
#include <circle/timer.hpp>

#include <string>
#include <vector>

namespace circle {

class CIRCLE_API menu : public popup
{
private:
    friend class menu_bar;

    property<bool> default_cascade_{true};
    property<bool> cascading_sub_menu_{false};

public: /*properties*/
    property<std::string> title;
    property<bool> cascade;
    property<unit> overlap{1};
    readonly_property<int, menu> count{0};
    property<int> current_index{-1};

public:
    menu();
    ~menu() override;
    void describe_accessibility(
        accessible_description& description) const override;

    // Like the default property of a QML Menu: any item becomes a row and a
    // menu a submenu, both owned by this menu.
    using child_container = menu;
    template <typename T>
    tracking_ptr<T> add()
    {
        if constexpr (detail::content_item_type<T>)
        {
            auto created = make_ptr<T>();
            tracking_ptr<T> result = created;
            insert_entry(row_count(), make_entry(std::move(created)));
            return result;
        }
        else
        {
            auto created = child_host().template add<T>();
            if constexpr (std::is_base_of_v<menu, T>)
            {
                add_menu(created);
            }
            return created;
        }
    }
    // Adds an existing row or submenu, which keeps its owner.
    void add(item_ptr row) { insert_row(row_count(), std::move(row), {}); }
    void add(tracking_ptr<menu> value) { add_menu(std::move(value)); }
    // After a child of the menu; a row of the menu moves there.
    void insert_after(const item_ptr& sibling, item_ptr row);
    void move_item(int from, int to);

    tracking_ptr<menu_item> add_item(std::string text);
    item_ptr item_at(int index) const;
    // Empty for a row of another type, such as a menu_separator.
    tracking_ptr<menu_item> menu_item_at(int index) const;
    void add_menu(tracking_ptr<menu> value);
    void insert_menu(int index, tracking_ptr<menu> value);
    tracking_ptr<menu> menu_at(int index) const;
    void remove_menu(const menu& value);
    tracking_ptr<menu> take_menu(int index);
    void dismiss() override;

protected:
    void set_visible(bool value) override;
    void update_implicit_size() override;
    void on_theme_changed() override;
    void dismiss_on_escape() override;
    bool outside_parent(point position) const override;
    void place(circle::scene& owner) override;

private:
    struct entry
    {
        item_ptr row;
        ptr<item> owner;
        scoped_connection row_destroyed;
        scoped_connection sub_menu_destroyed;
    };

    int row_count() const { return static_cast<int>(items_.size()); }
    static entry make_entry(ptr<item> row);
    void insert_row(int index, item_ptr row, const item_ptr& after);
    void insert_entry(int index, entry value, item_ptr after = {});
    void connect_menu_item(const tracking_ptr<menu_item>& row);
    void forget_row(const item_ptr& row);
    void erase_sub_menu(int index, bool destroying);
    int index_of(const item* row) const;
    void update_count_and_layout();
    void relayout();
    void focus_next(int direction);
    void update_current_item();
    void on_entry_hovered(const menu_item& row);
    void prepare_sub_menu(menu& owner);
    void open_sub_menu(const menu_item& row, bool select_first);
    void close_sub_menu();
    void return_to_parent();
    menu& root_menu();

    void show_current_item();

    tracking_ptr<flickable> view_;
    std::vector<entry> items_;
    tracking_ptr<menu> parent_menu_;
    tracking_ptr<menu> open_sub_menu_;
    ptr<timer> hover_timer_;
    signal<key_event&> horizontal_navigation_;
};

} // namespace circle
