#pragma once

#include <circle/animation.hpp>

#include <memory>

namespace circle {

template <typename T>
class property_action : public animation
{
    struct state
    {
        property_action* owner{};
        property<T>* target{};
        scoped_connection destroyed, moved;
        std::uint64_t generation{};
    };

public:
    property<T> value;

    property_action() : state_{std::make_shared<state>()}
    {
        state_->owner = this;
        running.value_changed() += [s = state_] {
            if (!s->owner)
            {
                return;
            }
            if (!*s->owner->running)
            {
                ++s->generation;
                return;
            }
            s->owner->require_start_permission();
            s->owner->completed_ = false;
            const auto generation = ++s->generation;
            if (!s->target)
            {
                s->owner->stop();
                return;
            }
            if (*s->owner->loops == 0 && !s->owner->managed_)
            {
                return;
            }
            try
            {
                const T next = *s->owner->value;
                if (*s->owner->loops != 0)
                {
                    *s->target = next;
                }
            }
            catch (...)
            {
                if (s->owner)
                {
                    s->owner->stop();
                }
                throw;
            }
            if (!s->owner || s->generation != generation)
            {
                return;
            }
            s->owner->running = false;
            if (s->owner && s->generation == generation + 1 &&
                !*s->owner->running)
            {
                s->owner->completed_ = true;
                s->owner->finished();
            }
        };
    }

    explicit property_action(property<T>& target) : property_action()
    {
        set_target(target);
    }

    ~property_action() override
    {
        state_->owner = nullptr;
        ++state_->generation;
        state_->destroyed.disconnect();
        state_->moved.disconnect();
    }

    void set_target(property<T>& target)
    {
        auto s = state_;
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
            [s](property<T>& target) { s->target = &target; });
    }

    void start() override { running = true; }
    void stop() override
    {
        completed_ = false;
        ++state_->generation;
        running = false;
    }

private:
    std::int64_t total_time() const override { return 0; }
    std::int64_t remaining_time() const override { return 0; }
    void advance_managed(int) override {}
    std::shared_ptr<state> state_;
};

} // namespace circle
