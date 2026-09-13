#pragma once

#include <circle/controls/abstract_button.hpp>

namespace circle {

class switch_control : public abstract_button
{
public:
    switch_control();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
