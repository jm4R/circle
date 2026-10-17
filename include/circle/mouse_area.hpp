#pragma once

#include <circle/export.hpp>

#include <circle/detail/connected_signal.hpp>
#include <circle/item.hpp>
#include <cstdint>
#include <limits>

namespace circle {
class timer;
class drag_handler;

class CIRCLE_API mouse_area_drag
{
public:
    enum axis_t
    {
        x_axis,
        y_axis,
        x_and_y_axis
    };

private:
    property<bool> active_{false};

public:
    property<item_ptr> target;
    property<axis_t> axis{x_and_y_axis};
    property<unit> minimum_x{std::numeric_limits<unit>::lowest()};
    property<unit> maximum_x{std::numeric_limits<unit>::max()};
    property<unit> minimum_y{std::numeric_limits<unit>::lowest()};
    property<unit> maximum_y{std::numeric_limits<unit>::max()};
    property<unit> threshold{10};
    property<bool> smoothed{true};
    property<bool> filter_children{false};
    const property<bool>& active{active_};
    friend class mouse_area;
};

class CIRCLE_API mouse_area : public item
{
public: /*properties*/
    property<bool> enabled{true};
    property<bool> contains_mouse;
    property<bool> pressed;
    property<bool> contains_press;
    property<int> press_and_hold_interval{800};
    mouse_area_drag drag;

    // QML MouseArea.pressed(mouse), renamed because it collides with the
    // pressed property. Rejecting the event leaves the area unpressed and
    // ignores the rest of the press, so no click follows.
    signal<mouse_event&> pressed_changed;
    signal<mouse_event&> clicked;
    signal<mouse_event&> released;
    detail::connected_signal<mouse_event&> press_and_hold;
    detail::connected_signal<mouse_event&> double_clicked;
    signal<mouse_event&> position_changed;
    signal<wheel_event&> wheel;
    signal<> canceled;
    signal<> entered;
    signal<> exited;

public:
    explicit mouse_area();
    ~mouse_area() override;

    bool is_mouse_target() const override;

protected:
    void cancel_pointer_state() override;
    void on_event(event& ev) override;

private:
    void start_hold_timer();
    void update_drag(const pointer_event& pointer);
    point drag_position(point scene) const;
    bool press_inside_{};
    bool double_click_{};
    bool held_{};
    std::uint64_t pointer_generation_{};
    bool dragged_{};
    mouse_event last_mouse_;
    point press_position_;
    point target_start_;
    ptr<timer> hold_timer_;
    ptr<drag_handler> filter_drag_;
};

} // namespace circle
