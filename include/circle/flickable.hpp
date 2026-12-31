#pragma once

#include <circle/export.hpp>

#include <circle/detail/velocity_tracker.hpp>
#include <circle/item.hpp>
#include <circle/reactive/property.hpp>

#include <memory>
#include <utility>

namespace circle {

class number_animation;
class timer;

class CIRCLE_API flickable : public item
{
public: /*properties*/
    property<unit> content_width{0};
    property<unit> content_height{0};
    property<unit> content_x{0};
    property<unit> content_y{0};
    property<bool> interactive{true};
    // Pixels per second squared, as QML flickDeceleration.
    property<unit> flick_deceleration{1500};
    property<unit> maximum_flick_velocity{2500};
    readonly_property<bool, flickable> moving{false};
    readonly_property<bool, flickable> dragging{false};
    readonly_property<bool, flickable> flicking{false};
    // Velocity in pixels per second while dragging or flicking, signed like
    // the finger movement (positive moves content towards its start), as in
    // QML.
    readonly_property<unit, flickable> horizontal_velocity{0};
    readonly_property<unit, flickable> vertical_velocity{0};

public: /*signals*/
    signal<> movement_started;
    signal<> movement_ended;
    signal<> flick_started;
    signal<> flick_ended;

public:
    flickable();
    ~flickable() override;

    // Starts a flick as if the finger left with this velocity (pixels per
    // second; positive scrolls towards the content's start).
    void flick(unit x_velocity, unit y_velocity);
    void cancel_flick();

    bool is_mouse_target() const override;

protected:
    void render_content(gfx::context ctx) override;
    void on_event(event& ev) override;
    void cancel_pointer_state() override;
    void draw(gfx::context ctx) override;
    std::pair<float, float> to_children_space(float local_x,
                                              float local_y) const override;
    std::pair<float, float> from_children_space(float child_x,
                                                float child_y) const override;
    // Moves the position together with a flick in progress, after content was
    // added or removed before the visible part.
    void shift_content_position(unit dx, unit dy);

private:
    bool can_scroll_horizontally() const;
    bool can_scroll_vertically() const;
    void clamp_content_position();

    void set_moving(bool value);
    void move_by_wheel();
    void finish_flick_axis();

    float drag_last_x_{0.0f};
    float drag_last_y_{0.0f};
    detail::velocity_tracker velocity_;
    ptr<number_animation> flick_x_;
    ptr<number_animation> flick_y_;
    int flick_axes_{};
    point flick_shift_{};
    std::unique_ptr<timer> wheel_timer_;
    // Cleared by an owning scroll_area whose wheel_enabled is false.
    bool owner_wheel_enabled_{true};

    friend class scroll_area;
};

} // namespace circle
