#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/property.hpp>

namespace circle {

class CIRCLE_API scroll_bar : public control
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
    property<bool>& pressed{pressed_};
    property<orientation_t> orientation{vertical};
    property<policy_t> policy{as_needed};
    property<float> position{0.0f};
    property<float> size{0.0f};
    property<float> minimum_size{0.05f};
    // While hovered, pressed or while the content of its scroll_area moves.
    property<bool> active{false};
    property<bool> interactive{true};
    property<unit> thickness{6};
    property<unit> padding{2};

public:
    scroll_bar();
    void describe_accessibility(
        accessible_description& description) const override;

    bool is_mouse_target() const override;

protected:
    void on_event(event& ev) override;
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;

private:
    bool shown() const;
    float track_length() const;
    float visual_size() const;
    float visual_position() const;
    void update_position_from_thumb(float local, float track);
    void update_active();
    // Set by the owning scroll_area while its content moves.
    void set_content_moving(bool value);
    float drag_offset_{0.0f};
    bool content_moving_{};

    friend class scroll_area;
};

} // namespace circle
