#pragma once

#include <circle/export.hpp>

#include <circle/controls/button.hpp>

namespace circle {

// Like the Basic style, ignores flat and hover: the background is always
// drawn, half transparent unless the button is down.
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
