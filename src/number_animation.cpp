#include <circle/number_animation.hpp>

#include <circle/timer.hpp>

#include <algorithm>
#include <chrono>
#include <vector>

namespace circle {

namespace detail {

struct animation_driver_impl
{
    timer tick_timer;
    std::vector<tracking_ptr<number_animation>> animations;
    std::chrono::steady_clock::time_point last_tick;

    animation_driver_impl()
    {
        tick_timer.interval = 16;
        tick_timer.repeat = true;
        tick_timer.triggered.connect([this] { tick(); });
    }

    void add(tracking_ptr<number_animation> anim)
    {
        animations.push_back(std::move(anim));
        if (!*tick_timer.running)
        {
            last_tick = std::chrono::steady_clock::now();
            tick_timer.start();
        }
    }

    void remove(number_animation* anim)
    {
        for (auto& p : animations)
            if (p.get() == anim)
            {
                p = {};
                break;
            }
    }

    void tick()
    {
        const auto now = std::chrono::steady_clock::now();
        const int delta = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now -
                                                                  last_tick)
                .count());
        last_tick = now;

        const auto n = animations.size();
        for (std::size_t i = 0; i < n; ++i)
            if (animations[i])
                animations[i]->advance(delta);

        animations.erase(
            std::remove_if(animations.begin(), animations.end(),
                           [](const auto& p) { return !p || !*p->running; }),
            animations.end());

        if (animations.empty())
            tick_timer.stop();
    }
};

animation_driver_impl& driver()
{
    static animation_driver_impl instance;
    return instance;
}

} // namespace detail

using detail::driver;

number_animation::number_animation(property<unit>& target) : target_{&target}
{
    from.value_changed().connect([this] { from_set_ = true; });
}

void number_animation::set_target(property<unit>& target)
{
    target_ = &target;
}

void number_animation::start()
{
    if (!target_)
        return;

    from_value_ = from_set_ ? *from : **target_;
    to_value_ = *to;
    elapsed_ = 0;
    current_loop_ = 0;
    running = true;

    detail::driver().add(tracking_from_this<number_animation>());
}

void number_animation::stop()
{
    running = false;
    detail::driver().remove(this);
}

void number_animation::advance(int delta_ms)
{
    if (!target_)
        return;

    elapsed_ += delta_ms;
    const int dur_val = *duration;
    const int dur = dur_val > 0 ? dur_val : 1;

    float t = static_cast<float>(elapsed_) / static_cast<float>(dur);
    if (t > 1.f)
        t = 1.f;

    const float et = easing(t);
    const float delta = et * static_cast<float>(to_value_ - from_value_);
    *target_ = from_value_ + static_cast<unit>(delta);

    if (elapsed_ >= dur)
    {
        ++current_loop_;
        const int lps = *loops;
        if (lps < 0 || current_loop_ < lps)
        {
            elapsed_ = 0;
        }
        else
        {
            *target_ = to_value_;
            running = false;
            finished();
        }
    }
}

} // namespace circle
