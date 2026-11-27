#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class CIRCLE_API tab_button : public abstract_button
{
public:
    tab_button();
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    circle::color default_icon_color() const override;
    bool next_check_state() const override { return true; }
};

} // namespace circle
