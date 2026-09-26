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

    signal<> clicked;

public:
    explicit mouse_area();

    bool is_mouse_target() const override;

protected:
    void cancel_pointer_state() override;
    void on_event(const event& ev) override;

private:
    bool press_inside_{};
};

} // namespace circle