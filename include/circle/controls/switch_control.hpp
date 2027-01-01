#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class CIRCLE_API switch_control : public abstract_button
{
public: /*properties*/
    // Where the handle is, from 0 to 1; between them only during a drag.
    readonly_property<unit, switch_control> position{0};

public:
    switch_control();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;
    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    bool next_check_state() const override;
    bool keeps_pressed_outside() const override { return true; }

    property<unit> indicator_progress_{0};

private:
    void update_motion();
    void end_drag();
    unit track_width() const;
    behavior<unit>* indicator_behavior_{};
    float press_x_{};
    bool pointer_down_{};
    bool dragging_{};
};

} // namespace circle
