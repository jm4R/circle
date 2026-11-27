#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

namespace circle {

class CIRCLE_API tool_separator : public control
{
public:
    enum orientation_t
    {
        vertical,
        horizontal
    };

public: /*properties*/
    property<orientation_t> orientation{vertical};

public:
    tool_separator();
    void describe_accessibility(
        accessible_description& description) const override;

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
