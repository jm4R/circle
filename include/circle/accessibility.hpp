#pragma once

#include <circle/export.hpp>

#include <circle/geometry.hpp>
#include <circle/item.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace circle {

class scene;

// Accessible.Role values, snake_case. no_role on the attached object means
// "use the item's default"; ignore an item with accessible::ignored.
enum class accessible_role
{
    no_role,
    button,
    check_box,
    radio_button,
    slider,
    spin_box,
    combo_box,
    editable_text,
    static_text,
    page_tab,
    page_tab_list,
    tool_bar,
    menu_bar,
    menu_item,
    popup_menu,
    dialog,
    progress_bar,
    scroll_bar,
    list,
    list_item,
    table,
    tree,
    tree_item,
    row,
    cell,
    column_header,
    row_header,
    grouping,
    separator,
    tool_tip,
    pane,
    graphic,
    alert
};

enum class accessible_state : std::uint32_t
{
    none = 0,
    focusable = 1u << 0,
    focused = 1u << 1,
    checkable = 1u << 2,
    checked = 1u << 3,
    mixed = 1u << 4,
    pressed = 1u << 5,
    disabled = 1u << 6,
    editable = 1u << 7,
    read_only = 1u << 8,
    multi_line = 1u << 9,
    password = 1u << 10,
    selected = 1u << 11,
    expanded = 1u << 12,
    modal = 1u << 13,
    // Without selected or expanded these tell that the item is not.
    selectable = 1u << 14,
    expandable = 1u << 15,
    // The current row of a list.
    current = 1u << 16
};

enum class accessible_action : std::uint32_t
{
    none = 0,
    press = 1u << 0,
    toggle = 1u << 1,
    increase = 1u << 2,
    decrease = 1u << 3,
    set_focus = 1u << 4,
    show_menu = 1u << 5
};

constexpr accessible_state operator|(accessible_state a, accessible_state b)
{
    return static_cast<accessible_state>(static_cast<std::uint32_t>(a) |
                                         static_cast<std::uint32_t>(b));
}
constexpr accessible_state& operator|=(accessible_state& a, accessible_state b)
{
    return a = a | b;
}
constexpr bool has_state(accessible_state value, accessible_state flag)
{
    return (static_cast<std::uint32_t>(value) &
            static_cast<std::uint32_t>(flag)) != 0;
}
constexpr accessible_action operator|(accessible_action a, accessible_action b)
{
    return static_cast<accessible_action>(static_cast<std::uint32_t>(a) |
                                          static_cast<std::uint32_t>(b));
}
constexpr accessible_action& operator|=(accessible_action& a,
                                        accessible_action b)
{
    return a = a | b;
}
constexpr bool has_action(accessible_action value, accessible_action flag)
{
    return (static_cast<std::uint32_t>(value) &
            static_cast<std::uint32_t>(flag)) != 0;
}

struct accessible_range
{
    double minimum{};
    double maximum{};
    double current{};

    friend bool operator==(const accessible_range&,
                           const accessible_range&) = default;
};

// What an item reports about itself. Controls fill defaults in
// item::describe_accessibility(); the attached `accessible` object overrides
// role, name and description.
struct accessible_description
{
    accessible_role role{accessible_role::no_role};
    std::string name;
    std::string description;
    std::string value;
    accessible_state states{accessible_state::none};
    accessible_action actions{accessible_action::none};
    // Of a slider and the like; value is its text.
    std::optional<accessible_range> range;
    // Size of a list, table or tree, with what is out of view.
    int row_count{-1};
    int column_count{-1};
    // Place of a list item, row or cell, from 0.
    int row{-1};
    int column{-1};
    // Depth of a row in a tree, from 0.
    int depth{-1};
};

// One node of a scene's semantic tree. Items without a role are flattened
// away: their children attach to the nearest described ancestor.
struct accessible_node : accessible_description
{
    item_ptr source;
    // For something that the source draws itself, its number there.
    int part{-1};
    rect bounds; // logical scene coordinates
    std::vector<accessible_node> children;
};

// QML Accessible attached properties.
class CIRCLE_API accessible : public attached_object
{
public: /*properties*/
    property<accessible_role> role{accessible_role::no_role};
    property<std::string> name;
    property<std::string> description;
    // Removes the item, but not its children, from the semantic tree.
    property<bool> ignored{false};

public:
    explicit accessible(item& owner);

private:
    item& owner_;
};

// Platform bridge. A scene notifies its adapter on the owner thread; the
// adapter pulls scene::accessibility_tree() and performs actions through
// scene::perform_accessibility_action(). Keep it outside control logic.
class CIRCLE_API accessibility_adapter
{
public:
    virtual ~accessibility_adapter() = default;

    // The semantic tree may have changed since the last notification;
    // coalesced like visual updates and delivered before the next frame.
    virtual void tree_changed(scene& owner) = 0;
    virtual void focus_changed(scene& owner, item* focused) = 0;
    // The scene is being destroyed or the adapter replaced.
    virtual void detached(scene& owner) { static_cast<void>(owner); }
};

CIRCLE_API accessible_description describe(const item& value);

// Appends the nodes of an item and of the items inside it.
CIRCLE_API void collect_accessible(const item& value,
                                   std::vector<accessible_node>& nodes);

} // namespace circle
