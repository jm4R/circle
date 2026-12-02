#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

namespace circle {

class CIRCLE_API separator : public control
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
    void describe_accessibility(
        accessible_description& description) const override;

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
