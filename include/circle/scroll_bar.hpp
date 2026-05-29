#pragma once

#include <circle/color.hpp>
#include <circle/item.hpp>
#include <circle/reactive/property.hpp>

namespace circle {

class scroll_bar : public item
{
public:
    enum orientation_t
    {
        vertical,
        horizontal
    };

    enum policy_t
    {
        as_needed,
        always_off,
        always_on
    };

public: /*properties*/
    property<orientation_t> orientation{vertical};
    property<policy_t> policy{as_needed};
    property<float> position{0.0f};
    property<float> size{0.0f};
    property<float> minimum_size{0.05f};
    property<bool> active{false};
    property<bool> interactive{true};
    property<bool> pressed{false};

    property<circle::color> bar_color{argb(0x80ffffff)};
    property<circle::color> bar_color_active{argb(0xc8ffffff)};
    property<unit> thickness{8};

public:
    scroll_bar();

    bool is_mouse_target() const override;

protected:
    void on_event(const event& ev) override;
    void draw(gfx::context ctx) override;

private:
    float visual_size() const;
    float visual_position() const;
    void update_position_from_thumb(float local, float track);
    float drag_offset_{0.0f};
};

} // namespace circle
