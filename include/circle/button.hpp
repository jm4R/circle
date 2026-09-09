#pragma once

#include <circle/abstract_button.hpp>

namespace circle {

class button : public abstract_button
{
public:
    button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
