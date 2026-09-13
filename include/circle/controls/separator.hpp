#pragma once

#include <circle/controls/control.hpp>

namespace circle {

class separator : public control
{
public:
    enum orientation_t
    {
        horizontal,
        vertical
    };

public: /*properties*/
    property<orientation_t> orientation{horizontal};
    property<unit> thickness{1};

public:
    separator();

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
