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
};

} // namespace circle
