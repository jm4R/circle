#include <circle/tap_handler.hpp>

#include <circle/scene.hpp>
#include <circle/timer.hpp>

#include <algorithm>
#include <cmath>

namespace circle {

namespace {

constexpr auto multi_tap_interval = std::chrono::milliseconds{400};

float distance(circle::point first, circle::point second)
{
    return std::hypot(first.x - second.x, first.y - second.y);
}

} // namespace

tap_handler::tap_handler(item& parent_item) : pointer_handler{parent_item} {}

tap_handler::~tap_handler() = default;

bool tap_handler::accepts_press(const event& ev) const
{
    if (ev.pointer.type != pointer_event_type::press)
    {
        return false;
    }

    const auto button_mask = ev.pointer.buttons;
    if (ev.pointer.device != pointer_device_type::touch &&
        *accepted_buttons != mouse_buttons::none &&
        (*accepted_buttons & button_mask) == mouse_buttons::none)
    {
        return false;
    }

    if (*accepted_modifiers == any_modifier)
    {
        return true;
    }
    const auto modifiers = ev.pointer.modifiers;
    return modifiers == *accepted_modifiers;
}

bool tap_handler::inside_bounds(const handler_point& value) const
{
    return parent && parent->contains_point(value.scene_position.x,
                                            value.scene_position.y);
}

bool tap_handler::exceeds_drag_threshold(const handler_point& value) const
{
    const circle::point delta{value.scene_position.x - press_scene_.x,
                              value.scene_position.y - press_scene_.y};
    return std::max(std::abs(delta.x), std::abs(delta.y)) >
           std::max(0, *drag_threshold);
}

void tap_handler::begin_press(const event& ev)
{
    pressed_button_ = ev.pointer.button;
    press_scene_ = {ev.pointer.position.x, ev.pointer.position.y};
    press_time_ = std::chrono::steady_clock::now();
    long_press_emitted_ = false;
    pressed_ = true;
    time_held_ = 0.0f;
    point_ = make_point(ev, press_scene_);
    remember_point(*point_);
    start_long_press_timer();
}

void tap_handler::update_held_time()
{
    if (!pressed_)
    {
        time_held_ = -1.0f;
        return;
    }

    const auto elapsed = std::chrono::steady_clock::now() - press_time_;
    time_held_ = std::chrono::duration<unit>(elapsed).count();
}

void tap_handler::cancel_gesture(const handler_point& value)
{
    stop_long_press_timer();
    pressed_ = false;
    time_held_ = -1.0f;
    canceled(value);
    reset_point();
}

void tap_handler::finish_press(const event& ev)
{
    const auto release_point = make_point(ev, press_scene_);
    point_ = release_point;
    remember_point(release_point);
    update_held_time();

    bool valid = *pressed_ && !long_press_emitted_;
    if (*long_press_threshold > 0 && *time_held >= *long_press_threshold)
    {
        valid = false;
    }
    if (*gesture_policy == gesture_policy_t::release_within_bounds &&
        !inside_bounds(release_point))
    {
        valid = false;
    }

    stop_long_press_timer();
    pressed_ = false;

    if (valid)
    {
        const auto now = std::chrono::steady_clock::now();
        const bool continues_sequence =
            last_tap_time_ != std::chrono::steady_clock::time_point{} &&
            now - last_tap_time_ <= multi_tap_interval &&
            pressed_button_ == last_tap_button_ &&
            distance(release_point.scene_position, last_tap_scene_) <=
                std::max(0, *drag_threshold);

        const int new_count = continues_sequence ? *tap_count_ + 1 : 1;
        tap_count_ = new_count;
        last_tap_time_ = now;
        last_tap_scene_ = release_point.scene_position;
        last_tap_button_ = pressed_button_;

        tapped(release_point, pressed_button_);
        if (new_count == 1)
        {
            single_tapped(release_point, pressed_button_);
        }
        else if (new_count == 2)
        {
            double_tapped(release_point, pressed_button_);
        }
    }

    time_held_ = -1.0f;
    reset_point();
}

void tap_handler::start_long_press_timer()
{
    stop_long_press_timer();
    auto* owner_scene = parent ? parent->scene() : nullptr;
    if (*long_press_threshold <= 0 || !owner_scene)
    {
        return;
    }

    if (!long_press_timer_)
    {
        long_press_timer_ =
            std::make_unique<timer>(owner_scene->runtime_service());
        long_press_timer_->repeat = false;
        long_press_timer_->triggered.connect([this] {
            if (!pressed_)
            {
                return;
            }
            update_held_time();
            long_press_emitted_ = true;
            long_pressed();
        });
    }

    const auto milliseconds =
        std::max(1U, static_cast<unsigned>(*long_press_threshold * 1000.0f));
    long_press_timer_->interval = milliseconds;
    long_press_timer_->restart();
}

void tap_handler::stop_long_press_timer()
{
    if (long_press_timer_ && long_press_timer_->running)
    {
        long_press_timer_->stop();
    }
}

void tap_handler::reset_point()
{
    point_ = handler_point{};
    pressed_button_ = mouse_button::none;
}

pointer_handler::event_result
    tap_handler::handle_pointer_event(const event& ev, const handler_point&)
{
    switch (ev.pointer.type)
    {
    case pointer_event_type::press:
        if (!accepts_press(ev))
        {
            return event_result::ignore;
        }
        begin_press(ev);
        return *gesture_policy == gesture_policy_t::drag_threshold
                   ? event_result::grab_passive
                   : event_result::grab_exclusive;

    case pointer_event_type::move:
    {
        if (!pressed_)
        {
            return event_result::release;
        }

        const auto current = make_point(ev, press_scene_);
        point_ = current;
        remember_point(current);
        update_held_time();

        const bool leaves_bounds =
            (*gesture_policy == gesture_policy_t::within_bounds ||
             *gesture_policy == gesture_policy_t::drag_within_bounds) &&
            !inside_bounds(current);
        const bool exceeds_threshold =
            *gesture_policy == gesture_policy_t::drag_threshold &&
            exceeds_drag_threshold(current);
        if (leaves_bounds || exceeds_threshold)
        {
            cancel_gesture(current);
            return event_result::release;
        }
        return *gesture_policy == gesture_policy_t::drag_threshold
                   ? event_result::grab_passive
                   : event_result::grab_exclusive;
    }

    case pointer_event_type::release:
        if (!pressed_)
        {
            return event_result::release;
        }
        // Releasing another held button leaves this gesture running.
        if (ev.pointer.button != pressed_button_)
        {
            return event_result::ignore;
        }
        finish_press(ev);
        return event_result::release;

    default:
        return event_result::ignore;
    }
}

void tap_handler::handle_grab_canceled(const handler_point&)
{
    stop_long_press_timer();
    pressed_ = false;
    time_held_ = -1.0f;
    reset_point();
}

} // namespace circle
