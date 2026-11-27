#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class menu;

// The delegate of a menu_bar: shows its menu's title and opens the menu when
// pressed.
class CIRCLE_API menu_bar_item : public abstract_button
{
public: /*properties*/
    property<tracking_ptr<circle::menu>> menu;
    property<bool> highlighted{false};

public: /*signals*/
    signal<> triggered;

public:
    menu_bar_item();
    void describe_accessibility(
        accessible_description& description) const override;
    void activate_mnemonic() override;

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    circle::color default_icon_color() const override;

private:
    void adopt_menu();
    void open_menu();

    scoped_connection title_changed_;
    scoped_connection menu_about_to_show_;
    scoped_connection menu_about_to_hide_;
};

} // namespace circle
