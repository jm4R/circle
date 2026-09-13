#pragma once

#include <circle/controls/control.hpp>

namespace circle {

class scroll_indicator : public control
{
public:
    enum class orientation_t
    {
        horizontal,
        vertical
    };

private:
    property<bool> horizontal_{false};
    property<bool> vertical_{true};
    property<float> visual_position_{0.0f};
    property<float> visual_size_{0.0f};

public: /*properties*/
    property<bool> active{false};
    property<orientation_t> orientation{orientation_t::vertical};
    property<float> position{0.0f};
    property<float> size{0.0f};
    property<float> minimum_size{0.0f};

    const property<bool>& horizontal{horizontal_};
    const property<bool>& vertical{vertical_};
    const property<float>& visual_position{visual_position_};
    const property<float>& visual_size{visual_size_};

public:
    scroll_indicator();

    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;

private:
    void update_metrics();
};

} // namespace circle
