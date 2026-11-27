#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class CIRCLE_API menu_item : public abstract_button
{
public: /*properties*/
    property<std::string> shortcut;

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
