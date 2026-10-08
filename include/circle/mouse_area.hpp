#pragma once

#include <circle/item.hpp>

namespace circle {
class mouse_area : public item
{
public: /*properties*/
    property<bool> enabled{true};
    property<bool> contains_mouse;
    property<bool> pressed;
    property<bool> contains_press;

    // QML MouseArea.pressed(mouse), renamed because it collides with the
    // pressed property. Rejecting the event leaves the area unpressed and
    // ignores the rest of the press, so no click follows.
    signal<mouse_event&> pressed_changed;
    signal<> clicked;

public:
    explicit mouse_area();

    bool is_mouse_target() const override;

protected:
    void cancel_pointer_state() override;
    void on_event(event& ev) override;

private:
    bool press_inside_{};
};

} // namespace circle
