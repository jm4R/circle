#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>
#include <circle/item.hpp>
#include <circle/object.hpp>
#include <circle/reactive/property.hpp>

#include <vector>

namespace circle {

// QML ButtonGroup: groups buttons that are not necessarily siblings. The
// group observes its buttons and never owns them.
class CIRCLE_API button_group : public object
{
public: /*properties*/
    property<bool> exclusive{true};
    // Assigning a member checks it; assigning null in an exclusive group
    // unchecks the current button.
    property<tracking_ptr<abstract_button>> checked_button;
    readonly_property<circle::check_state, button_group> check_state{
        circle::check_state::unchecked};

public: /*signals*/
    signal<abstract_button&> clicked;
    signal<> buttons_changed;

public:
    button_group();
    ~button_group() override;

    void add_button(abstract_button& button);
    void remove_button(abstract_button& button);
    std::vector<tracking_ptr<abstract_button>> buttons() const;

protected:
    void set_check_state(circle::check_state value) { check_state.set(value); }

private:
    friend class abstract_button;
    struct member
    {
        tracking_ptr<abstract_button> button;
        scoped_connection clicked;
        scoped_connection destroyed;
    };

    void update_checked(abstract_button& button, bool checked);
    void update_check_state();
    void erase_member(const tracking_ptr<abstract_button>& button);

    std::vector<member> members_;
    bool updating_{};
};

// QML ButtonGroup.group attached to an abstract_button.
class CIRCLE_API button_group_attached : public attached_object
{
public:
    explicit button_group_attached(item& owner);

    property<tracking_ptr<button_group>> group;

private:
    item& owner_;
};

} // namespace circle
