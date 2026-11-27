#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class CIRCLE_API button : public abstract_button
{
public: /*properties*/
    property<bool> flat{false};
    property<bool> highlighted{false};

public:
    button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    circle::color default_icon_color() const override;
};

} // namespace circle
