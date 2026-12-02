#pragma once

#include <circle/read_only_property.hpp>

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
    const read_only_property<bool> active{active_};
    friend class mouse_area;
};

class CIRCLE_API mouse_area : public item
{
private:
    property<bool> contains_mouse_{false};
    property<bool> pressed_{false};
    property<bool> contains_press_{false};

public: /*properties*/
    property<bool> enabled{true};
    // Like Qt, without hover the area tracks the pointer only while pressed.
    property<bool> hover_enabled{false};
    const read_only_property<bool> contains_mouse{contains_mouse_};
    const read_only_property<bool> pressed{pressed_};
    const read_only_property<bool> contains_press{contains_press_};
    property<int> press_and_hold_interval{800};
    // QML acceptedButtons: presses of other buttons are not accepted and
    // reach the items below.
    property<mouse_buttons> accepted_buttons{mouse_buttons::left};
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
    // As in QML, an unconnected wheel signal leaves the event to the items
    // below, so a mouse_area inside a flickable does not block scrolling.
    detail::connected_signal<wheel_event&> wheel;
    signal<> canceled;
    signal<> entered;
    signal<> exited;

public:
    explicit mouse_area();
    ~mouse_area() override;

    bool is_mouse_target() const override;

protected:
    bool is_hover_target() const override;
    void on_hover(bool inside) override;
    void cancel_pointer_state() override;
    void on_event(event& ev) override;

private:
    void start_hold_timer();
    void update_drag(const pointer_event& pointer);
    point drag_position(point scene) const;
    bool press_inside_{};
    mouse_buttons pressed_buttons_{mouse_buttons::none};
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
