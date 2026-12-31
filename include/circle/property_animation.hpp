#pragma once

#include <circle/interpolator.hpp>
#include <circle/number_animation.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace circle {

// QML PropertyAnimation: animates a property of any type that
// circle::interpolator can blend. An unset `from` starts at the target's
// current value. It is a number_animation driving a hidden 0..1 progress, so
// it composes in groups like any animation; use only the members declared here
// (and duration, easing, loops), not the numeric from/to/set_target.
template <typename T>
class property_animation : public number_animation
{
    static_assert(!std::same_as<T, unit>,
                  "Use number_animation for property<unit>");

public:
    property<std::optional<T>> from;
    property<T> to;

    property_animation() { attach(); }
    explicit property_animation(circle::runtime& owner)
        : number_animation{owner}
    {
        attach();
    }
    explicit property_animation(property<T>& target) : property_animation()
    {
        set_target(target);
    }

    ~property_animation() override
    {
        state_->owner = nullptr;
        ++state_->generation;
        state_->destroyed.disconnect();
        state_->moved.disconnect();
    }

    void set_target(property<T>& target)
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
        s->moved = target.moved().connect(
            [s](property<T>& value) { s->target = &value; });
    }

    void stop() override
    {
        ++state_->generation;
        number_animation::stop();
    }

private:
    template <typename>
    friend class behavior;

    struct state
    {
        property_animation* owner{};
        property<T>* target{};
        scoped_connection destroyed;
        scoped_connection moved;
        std::function<void(const T&)> output;
        // Values of the playback in progress.
        T first{}, last{};
        std::uint64_t generation{};
    };

    void attach()
    {
        state_->owner = this;
        number_animation::from = 0;
        number_animation::to = 1;
        const auto sample = [s = state_](unit progress) {
            if (!s->owner)
            {
                return;
            }
            // The ends are exact whatever the type's arithmetic.
            const T value = progress == 0 ? s->first
                            : progress == 1
                                ? s->last
                                : interpolate(s->first, s->last, progress);
            if (s->output)
            {
                s->output(value);
            }
            else if (s->target)
            {
                *s->target = value;
            }
        };
        const auto prepare = [s = state_] {
            if (!s->owner)
            {
                return;
            }
            const auto& start = *s->owner->from;
            s->last = *s->owner->to;
            s->first = start ? *start : s->target ? **s->target : s->last;
        };
        number_animation::set_output(sample, prepare);
    }

    // Used by Behavior in place of a target.
    void set_output(std::function<void(const T&)> output)
    {
        stop();
        state_->output = std::move(output);
    }

    bool has_target() const { return state_->target || state_->output; }

    void restart(const T& first, const T& last)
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
        number_animation::restart(0, 1);
    }

    std::shared_ptr<state> state_{std::make_shared<state>()};
};

} // namespace circle
