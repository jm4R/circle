#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/signal.hpp>

namespace circle {

// A round knob for a value of a range.
class CIRCLE_API dial : public control
{
public:
    enum snap_mode_t
    {
        no_snap,
        snap_always,
        snap_on_release
    };

    // What a drag with the pointer does.
    enum input_mode_t
    {
        // The handle turns towards the pointer.
        circular,
        // The distance in one direction changes the value.
        horizontal,
        vertical
    };

    enum wrap_direction_t
    {
        clockwise,
        counter_clockwise
    };

public: /*properties*/
    property<unit> from{0};
    property<unit> to{1};
    property<unit> value{0};
    property<unit> step_size{0};
    property<snap_mode_t> snap_mode{no_snap};
    property<input_mode_t> input_mode{circular};
    property<bool> live{true};
    // Lets a circular drag continue from one end to the other.
    property<bool> wrap{false};
    // Degrees clockwise from the top.
    property<unit> start_angle{-140};
    property<unit> end_angle{140};
    readonly_property<unit, dial> position{0};
    readonly_property<unit, dial> angle{-140};

public: /*signals*/
    // The user changed the position.
    signal<> moved;
    signal<wrap_direction_t> wrapped;

public:
    dial();

    void increase();
    void decrease();

    void describe_accessibility(
        accessible_description& description) const override;
    bool perform_accessibility_action(accessible_action action) override;

protected:
    void draw(gfx::context ctx) override;
    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    void update_implicit_size() override;

private:
    unit bounded(unit candidate) const;
    unit value_at(unit place) const;
    void clamp_value();
    void show_position(unit place);
    void update_position();
    void step_to(unit candidate);
    void drag_to(point local, bool released);

    point press_;
    unit press_position_{};
    bool dragging_{};
    bool clamping_{};
};

} // namespace circle
