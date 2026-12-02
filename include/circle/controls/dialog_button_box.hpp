#pragma once

#include <circle/export.hpp>

#include <circle/controls/button.hpp>
#include <circle/controls/container.hpp>

#include <map>

namespace circle {
struct standard_button_constants
{
    enum standard_button_t : unsigned
    {
        no_button = 0,
        ok = 0x400,
        save = 0x800,
        save_all = 0x1000,
        open_button = 0x2000,
        yes = 0x4000,
        yes_to_all = 0x8000,
        no = 0x10000,
        no_to_all = 0x20000,
        abort = 0x40000,
        retry = 0x80000,
        ignore = 0x100000,
        close_button = 0x200000,
        cancel = 0x400000,
        discard = 0x800000,
        help = 0x1000000,
        apply = 0x2000000,
        reset_button = 0x4000000,
        restore_defaults = 0x8000000
    };
    enum button_role_t
    {
        invalid_role = -1,
        accept_role,
        reject_role,
        destructive_role,
        action_role,
        help_role,
        yes_role,
        no_role,
        reset_role,
        apply_role
    };
};

// Standard buttons are owned entries kept ahead of custom ones; custom
// buttons added through the container API are observed and take their role
// from item::attached<dialog_button_box_attached>().button_role.
class CIRCLE_API dialog_button_box : public container,
                                     public standard_button_constants
{
public:
    property<unsigned> standard_buttons{no_button};
    signal<abstract_button*> clicked;
    signal<> accepted;
    signal<> rejected;
    signal<> applied;
    signal<> discarded;
    signal<> help_requested;
    signal<> reset;
    dialog_button_box();
    tracking_ptr<button> standard_button(standard_button_t value) const;
    static button_role_t button_role(standard_button_t value);

protected:
    void on_theme_changed() override;
    void content_added(item& content) override;
    void content_changed() override;

private:
    void rebuild();
    void relayout();
    void emit_role(button_role_t role);
    std::map<standard_button_t, tracking_ptr<button>> buttons_;
    bool arranging_{};
};

// QML DialogButtonBox.buttonRole attached to a button.
class CIRCLE_API dialog_button_box_attached : public attached_object
{
public:
    property<standard_button_constants::button_role_t> button_role{
        standard_button_constants::invalid_role};
};
} // namespace circle
