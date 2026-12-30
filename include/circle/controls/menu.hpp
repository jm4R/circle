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

    tracking_ptr<menu_item> add_item(std::string text);
    tracking_ptr<menu_item> item_at(int index) const;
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
        ptr<menu_item> row;
        scoped_connection sub_menu_destroyed;
    };

    int row_count() const { return static_cast<int>(items_.size()); }
    tracking_ptr<menu_item> insert_entry(int index, entry value);
    void erase_sub_menu(int index, bool destroying);
    int index_of(const menu_item& row) const;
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
