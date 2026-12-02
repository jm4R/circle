#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>
#include <circle/read_only_property.hpp>

namespace circle {

class menu;

class CIRCLE_API menu_item : public abstract_button
{
private:
    friend class menu;
    class sub_menu_arrow;
    void attach_arrow();
    property<tracking_ptr<circle::menu>> menu_;
    property<tracking_ptr<circle::menu>> sub_menu_;
    ptr<item> default_arrow_;
    item_ptr attached_arrow_;
    scoped_connection arrow_width_changed_;
    scoped_connection arrow_destroyed_;

public: /*properties*/
    property<std::string> shortcut;
    property<bool> highlighted{false};
    property<item_ptr> arrow;
    const read_only_property<tracking_ptr<circle::menu>> menu{menu_};
    const read_only_property<tracking_ptr<circle::menu>> sub_menu{sub_menu_};

public: /*signals*/
    signal<> triggered;

public:
    menu_item();
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    // QQuickMenuItem also clicks on Return and Enter.
    bool accepts_click_key(key_code key) const override;
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    circle::color default_icon_color() const override;
};

} // namespace circle
