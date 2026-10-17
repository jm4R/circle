#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/pointer_handler.hpp>

#include <chrono>
#include <cstdint>
#include <memory>

namespace circle {

class timer;

class CIRCLE_API tap_handler : public pointer_handler
{
public:
    enum class gesture_policy_t
    {
        drag_threshold,
        within_bounds,
        release_within_bounds,
        drag_within_bounds
    };

    static constexpr auto any_modifier = key_modifiers::any;

private:
    property<handler_point> point_;
    property<bool> pressed_{false};
    property<int> tap_count_{0};
    property<unit> time_held_{-1.0f};

public: /*properties*/
    property<mouse_buttons> accepted_buttons{mouse_buttons::left};
    property<key_modifiers> accepted_modifiers{any_modifier};
    property<gesture_policy_t> gesture_policy{
        gesture_policy_t::drag_threshold};
    property<unit> long_press_threshold{0.8f};

    const read_only_property<handler_point> point{point_};
    const read_only_property<bool> pressed{pressed_};
    const read_only_property<int> tap_count{tap_count_};
    const read_only_property<unit> time_held{time_held_};

public: /*signals*/
    signal<const handler_point&, mouse_button> double_tapped;
    signal<> long_pressed;
    signal<const handler_point&, mouse_button> single_tapped;
    signal<const handler_point&, mouse_button> tapped;

public:
    explicit tap_handler(item& parent_item);
    ~tap_handler() override;

protected:
    event_result handle_pointer_event(const event& ev,
                                      const handler_point& point) override;
    void handle_grab_canceled(const handler_point& point) override;

private:
    bool accepts_press(const event& ev) const;
    bool inside_bounds(const handler_point& value) const;
    bool exceeds_drag_threshold(const handler_point& value) const;
    void begin_press(const event& ev);
    void update_held_time();
    void cancel_gesture(const handler_point& value);
    void finish_press(const event& ev);
    void start_long_press_timer();
    void stop_long_press_timer();
    void reset_point();

    circle::point press_scene_;
    circle::point last_tap_scene_;
    mouse_button pressed_button_{};
    mouse_button last_tap_button_{};
    bool long_press_emitted_{};
    std::chrono::steady_clock::time_point press_time_;
    std::chrono::steady_clock::time_point last_tap_time_;
    std::unique_ptr<timer> long_press_timer_;
};

} // namespace circle
