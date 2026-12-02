#include <circle/color_animation.hpp>

#include <algorithm>
#include <cmath>

namespace circle {

struct color_animation::color_state
{
    color_animation* owner{};
    property<circle::color>* target{};
    scoped_connection destroyed;
    scoped_connection moved;
    circle::color first;
};

namespace {

std::uint8_t mix(std::uint8_t first, std::uint8_t last, unit progress)
{
    const auto value = static_cast<float>(first) +
                       (static_cast<float>(last) - static_cast<float>(first)) *
                           static_cast<float>(progress);
    return static_cast<std::uint8_t>(std::clamp(std::lround(value), 0l, 255l));
}

} // namespace

color_animation::color_animation()
    : color_state_{std::make_shared<color_state>()}
{
    attach();
}

color_animation::color_animation(circle::runtime& owner)
    : number_animation{owner}, color_state_{std::make_shared<color_state>()}
{
    attach();
}

color_animation::color_animation(property<circle::color>& target)
    : color_animation()
{
    set_target(target);
}

color_animation::~color_animation()
{
    color_state_->owner = nullptr;
    color_state_->destroyed.disconnect();
    color_state_->moved.disconnect();
}

void color_animation::attach()
{
    color_state_->owner = this;
    number_animation::from = 0;
    number_animation::to = 1;
    auto s = color_state_;
    set_output([s](unit progress) {
        if (!s->owner || !s->target)
        {
            return;
        }
        const auto last = *s->owner->to;
        const auto first = s->first;
        *s->target = circle::color{
            mix(first.r, last.r, progress), mix(first.g, last.g, progress),
            mix(first.b, last.b, progress), mix(first.a, last.a, progress)};
    });
    // Registered after number_animation's own handler, which has already
    // begun playback; the first sample arrives on the next tick.
    running.value_changed() += [s](bool value) {
        if (!value || !s->owner)
        {
            return;
        }
        const auto& start = *s->owner->from;
        s->first = start ? *start : (s->target ? **s->target : *s->owner->to);
    };
}

void color_animation::set_target(property<circle::color>& target)
{
    stop();
    auto s = color_state_;
    s->destroyed.disconnect();
    s->moved.disconnect();
    s->target = &target;
    s->destroyed = target.before_destroyed().connect([s] {
        s->target = nullptr;
        if (s->owner)
        {
            s->owner->stop();
        }
    });
    s->moved = target.moved().connect(
        [s](property<circle::color>& value) { s->target = &value; });
}

pause_animation::pause_animation()
{
    set_output([](unit) {});
}

pause_animation::pause_animation(circle::runtime& owner)
    : number_animation{owner}
{
    set_output([](unit) {});
}

} // namespace circle
