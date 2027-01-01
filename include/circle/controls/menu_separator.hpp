#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

namespace circle {

// A line between groups of items in a menu.
class CIRCLE_API menu_separator : public control
{
public:
    menu_separator();
    void describe_accessibility(
        accessible_description& description) const override;

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
