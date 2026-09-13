#pragma once

#include <circle/pointer_handler.hpp>

#include <chrono>
#include <cstdint>
#include <SDL3/SDL_mouse.h>
#include <memory>

namespace circle {

class timer;

class tap_handler : public pointer_handler
{
public:
    enum class gesture_policy_t
    {
        drag_threshold,
        within_bounds,
        release_within_bounds,
        drag_within_bounds
    };

    static constexpr std::uint32_t any_modifier = 0xffffffffU;

private:
    property<handler_point> point_;
    property<bool> pressed_{false};
    property<int> tap_count_{0};
    property<unit> time_held_{-1.0f};

public: /*properties*/
    property<std::uint32_t> accepted_buttons{SDL_BUTTON_LMASK};
    property<std::uint32_t> accepted_modifiers{any_modifier};
    property<gesture_policy_t> gesture_policy{
        gesture_policy_t::drag_threshold};
    property<unit> long_press_threshold{0.8f};

    const property<handler_point>& point{point_};
    const property<bool>& pressed{pressed_};
    const property<int>& tap_count{tap_count_};
    const property<unit>& time_held{time_held_};

public: /*signals*/
    signal<const handler_point&, std::uint8_t> double_tapped;
    signal<> long_pressed;
    signal<const handler_point&, std::uint8_t> single_tapped;
    signal<> tap_count_changed;
    signal<const handler_point&, std::uint8_t> tapped;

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
    std::uint8_t pressed_button_{};
    std::uint8_t last_tap_button_{};
    bool long_press_emitted_{};
    std::chrono::steady_clock::time_point press_time_;
    std::chrono::steady_clock::time_point last_tap_time_;
    std::unique_ptr<timer> long_press_timer_;
};

} // namespace circle
