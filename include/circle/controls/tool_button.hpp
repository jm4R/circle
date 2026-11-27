#pragma once

#include <circle/export.hpp>

#include <circle/controls/button.hpp>

namespace circle {

// Like the Basic style, ignores flat: the background appears only while the
// button is hovered, pressed, checked, highlighted or has visual focus.
class CIRCLE_API tool_button : public button
{
public:
    tool_button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    circle::color default_icon_color() const override;
};

} // namespace circle
