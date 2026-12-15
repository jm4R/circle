#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>

namespace circle {

class CIRCLE_API slider : public control
{
public:
    enum orientation_t
    {
        horizontal,
        vertical
    };

    enum snap_mode_t
    {
        no_snap,
        snap_always,
        snap_on_release
    };

public: /*properties*/
    property<bool>& pressed{pressed_};
    property<unit> from{0};
    property<unit> to{1};
    property<unit> value{0};
    property<unit> step_size{0};
    property<snap_mode_t> snap_mode{no_snap};
    property<bool> live{true};
    property<orientation_t> orientation{horizontal};
    // QML position/visualPosition: the value as a 0..1 fraction; the visual
    // one grows upwards for a vertical slider.
    read_only_property<unit, slider> position{0};
    read_only_property<unit, slider> visual_position{0};

public: /*signals*/
    signal<> moved;

public:
    slider();
    void describe_accessibility(
        accessible_description& description) const override;
    bool perform_accessibility_action(accessible_action action) override;

    // QML increase()/decrease(): step_size, or 0.1 when it is zero.
    void increase();
    void decrease();

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    void update_implicit_size() override;

private:
    unit bounded(unit candidate) const;
    unit snapped(unit candidate) const;
    void clamp_value();
    void update_position();
    void set_position_from_value(unit candidate);
    void set_from_local(float x, float y, bool released);
    void adjust(int steps);
    bool clamping_{};
};

} // namespace circle
