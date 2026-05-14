#include <circle/number_animation.hpp>

#include <circle/animation_driver.hpp>

namespace circle {

number_animation::number_animation(property<unit>& target) : target_{&target}
{
    from.value_changed().connect([this] { from_set_ = true; });
    running.value_changed().connect([this] {
        if (*running)
        {
            if (!target_)
                return;

            from_value_ = from_set_ ? *from : **target_;
            to_value_ = *to;
            elapsed_ = 0;
            current_loop_ = 0;

            animation_driver::instance().add(
                tracking_from_this<number_animation>());
        }
        else
        {
            animation_driver::instance().remove(this);
        }
    });
}

void number_animation::set_target(property<unit>& target)
{
    target_ = &target;
}

void number_animation::start()
{
    running = true;
}

void number_animation::stop()
{
    running = false;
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
