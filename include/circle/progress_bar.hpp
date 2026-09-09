#pragma once

#include <circle/control.hpp>

namespace circle {

class progress_bar : public control
{
public: /*properties*/
    property<unit> from{0};
    property<unit> to{1};
    property<unit> value{0};

public:
    progress_bar();

    float position() const;
    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;

private:
    void clamp_value();
    bool clamping_{};
};

} // namespace circle
