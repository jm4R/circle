#include <algorithm>
#include <circle/animation_driver.hpp>
#include <circle/diagnostics.hpp>
#include <circle/number_animation.hpp>
#include <circle/runtime.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
namespace circle {
struct number_animation::state
{
    number_animation* owner{};
    property<unit>* target{};
    scoped_connection destroyed;
    scoped_connection moved;
    std::function<void(unit)> output;
    std::function<void()> prepare;
    std::shared_ptr<animation_tick> tick;
    animation_driver* driver{};
    std::uint64_t generation{};
    unit first{}, last{};
    std::int64_t elapsed{};
    std::int64_t loop{};
};
number_animation::number_animation() : state_{std::make_shared<state>()}
{
    state_->owner = this;
    if (auto* owner = runtime::current())
    {
        state_->driver = &owner->animation_driver();
    }
    // Like QQuickNumberAnimation::setDuration, a negative duration is
    // rejected and the previous one kept.
    duration.value_changed() += [this](int value) {
        if (value >= 0)
        {
            accepted_duration_ = value;
            return;
        }
        report_diagnostic({diagnostic_category::other,
                           "NumberAnimation: Cannot set a duration of < 0"});
        duration = accepted_duration_;
    };
    running.value_changed() += [s = state_] {
        auto* owner = s->owner;
        if (!owner)
        {
            return;
        }
        if (*owner->running)
        {
            owner->require_start_permission();
            owner->begin();
        }
        else
        {
            ++s->generation;
            if (s->tick && s->tick->active)
            {
                s->driver->remove(s->tick);
            }
        }
    };
}
number_animation::number_animation(circle::runtime& owner) : number_animation()
{
    state_->driver = &owner.animation_driver();
}
number_animation::number_animation(property<unit>& target) : number_animation()
{
    set_target(target);
}
number_animation::number_animation(circle::runtime& owner,
                                   property<unit>& target)
    : number_animation{owner}
{
    set_target(target);
}
number_animation::~number_animation()
{
    auto s = state_;
    s->owner = nullptr;
    ++s->generation;
    if (s->tick && s->tick->active)
    {
        s->driver->remove(s->tick);
    }
    s->destroyed.disconnect();
    s->moved.disconnect();
    // advance() retains state while calling output. Leave the callable alive
    // until that invocation unwinds, even if the animator is destroyed in it.
}
void number_animation::set_target(property<unit>& target)
{
    auto s = state_;
    if (s->output)
    {
        throw std::logic_error("animation is controlled by Behavior");
    }
    stop();
    if (!s->owner)
    {
        return;
    }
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
    s->moved =
        target.moved().connect([s](property<unit>& p) { s->target = &p; });
}
void number_animation::set_output(std::function<void(unit)> output,
                                  std::function<void()> prepare)
{
    stop();
    state_->target = nullptr;
    state_->destroyed.disconnect();
    state_->moved.disconnect();
    state_->output = std::move(output);
    state_->prepare = std::move(prepare);
}
bool number_animation::has_target() const
{
    return state_->target || bool(state_->output);
}
void number_animation::start()
{
    running = true;
}
void number_animation::stop()
{
    completed_ = false;
    // Also cancel a restart that is still configuring from/to.
    ++state_->generation;
    running = false;
}
void number_animation::restart(unit first, unit last)
{
    auto s = state_;
    const auto generation = ++s->generation;
    from = first;
    if (!s->owner || s->generation != generation)
    {
        return;
    }
    to = last;
    if (!s->owner || s->generation != generation)
    {
        return;
    }
    if (*running)
    {
        begin();
    }
    else
    {
        start();
    }
}
void number_animation::begin()
{
    completed_ = false;
    auto s = state_;
    if (!s->target && !s->output)
    {
        running = false;
        return;
    }
    ++s->generation;
    if (s->prepare)
    {
        s->prepare();
    }
    s->first = std::isnan(*from) ? (s->target ? **s->target : unit{}) : *from;
    s->last = *to;
    s->elapsed = 0;
    s->loop = 0;
    if (*loops == 0)
    {
        if (!managed_)
        {
            return;
        }
        const auto generation = s->generation;
        running = false;
        if (s->owner && s->generation == generation + 1 && !*s->owner->running)
        {
            s->owner->completed_ = true;
            s->owner->finished();
        }
        return;
    }
    if (managed_)
    {
        return;
    }
    if (*duration == 0)
    {
        // As in Qt, a zero-length animation completes inside start().
        const auto generation = s->generation;
        advance(s, 1);
        if (!s->owner || s->generation != generation || !*running)
        {
            return;
        }
    }
    if (!s->tick)
    {
        s->tick = std::make_shared<animation_tick>();
        s->tick->active = false;
        s->tick->advance = [weak = std::weak_ptr<state>{s}](int delta) {
            if (auto s = weak.lock(); s && s->owner)
            {
                advance(s, delta);
            }
        };
    }
    if (s->tick->active)
    {
        s->driver->reschedule(s->tick);
    }
    else
    {
        if (!s->driver)
        {
            throw std::logic_error("number_animation: construct with an active "
                                   "or explicit runtime");
        }
        s->driver->add(s->tick);
    }
}
void number_animation::advance(const std::shared_ptr<state>& s, int delta_ms)
{
    auto* owner = s->owner;
    if (!owner)
    {
        return;
    }
    const auto generation = s->generation;
    const auto duration = std::max(1, *owner->duration);
    const auto elapsed = s->elapsed + std::max(0, delta_ms);
    const auto completed_loops = elapsed / duration;
    const auto loops = *owner->loops;
    const bool finished =
        loops >= 0 &&
        completed_loops >= std::max<std::int64_t>(1, loops - s->loop);
    s->elapsed = elapsed % duration;
    s->loop += completed_loops;

    const auto ease = *owner->easing;
    const bool at_end =
        finished || (*owner->duration == 0 && completed_loops > 0);
    const auto sample =
        at_end ? s->last
               : s->first + ease(static_cast<unit>(s->elapsed) / duration) *
                                (s->last - s->first);
    if (!s->owner || s->generation != generation)
    {
        return;
    }
    if (s->output)
    {
        s->output(sample);
    }
    else if (s->target)
    {
        *s->target = sample;
    }
    if (!s->owner || s->generation != generation)
    {
        return;
    }
    if (finished)
    {
        s->owner->running = false;
        if (!s->owner || s->generation != generation + 1 || *s->owner->running)
        {
            return;
        }
        s->owner->completed_ = true;
        s->owner->finished();
    }
}

std::int64_t number_animation::total_time() const
{
    return *loops < 0
               ? std::numeric_limits<std::int64_t>::max()
               : std::int64_t(std::max(1, *duration)) * std::max(0, *loops);
}

std::int64_t number_animation::remaining_time() const
{
    if (*loops < 0)
    {
        return std::numeric_limits<std::int64_t>::max();
    }
    const auto remaining_loops =
        std::max<std::int64_t>(0, *loops - state_->loop);
    return std::max<std::int64_t>(0, std::max(1, *duration) * remaining_loops -
                                         state_->elapsed);
}

void number_animation::advance_managed(int delta_ms)
{
    auto s = state_;
    while (s->owner && *s->owner->running && delta_ms > 0)
    {
        const auto generation = s->generation;
        const int step = static_cast<int>(std::min<std::int64_t>(
            delta_ms, std::max<std::int64_t>(
                          1, std::max(1, *s->owner->duration) - s->elapsed)));
        advance(s, step);
        delta_ms -= step;
        if (!s->owner || s->generation != generation)
        {
            break;
        }
    }
}
} // namespace circle
