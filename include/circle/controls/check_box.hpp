#pragma once

#include <circle/controls/abstract_button.hpp>

namespace circle {

class check_box : public abstract_button
{
public:
    check_box();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

    property<unit> indicator_progress_{0};

private:
    void update_motion();
    behavior* indicator_behavior_{};
};

} // namespace circle
