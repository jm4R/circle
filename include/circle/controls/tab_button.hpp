#pragma once

#include <circle/controls/abstract_button.hpp>

namespace circle {

class tab_button : public abstract_button
{
public:
    tab_button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    bool next_check_state() const override { return true; }
};

} // namespace circle
