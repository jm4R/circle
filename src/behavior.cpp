#include <circle/behavior.hpp>
#include <cstdint>
#include <stdexcept>

namespace circle {

struct behavior::state
{
    behavior* owner{};
    interceptor_handle<unit> publication;
    property<unit> target;
    std::uint64_t generation{};
};

behavior::behavior(property<unit>& target, ptr<number_animation> animation)
    : animation_{std::move(animation)}, state_{std::make_shared<state>()}
{
    if (!animation_ || *animation_->running || animation_->has_target())
    {
        throw std::logic_error("Behavior requires an idle, unbound animator");
    }
    auto s = state_;
    s->owner = this;
    s->target = *target;
    s->publication = target.intercept(
        [weak = std::weak_ptr<state>{s}](change_request<unit>& request) {
            auto s = weak.lock();
            if (!s || !s->owner)
            {
                return;
            }
            const unit goal = request.value();
            if (*s->target == goal)
            {
                request.defer();
                return;
            }
            const auto generation = ++s->generation;
            const auto current = s->publication.current();
            if (!current)
            {
                request.defer();
                return;
            }
            s->target = goal;
            if (!s->owner || generation != s->generation)
            {
                request.defer();
                return;
            }
            if (!*s->owner->enabled || *s->owner->animation_->duration <= 0 ||
                *current == goal)
            {
                s->owner->animation_->stop();
                if (!s->owner || generation != s->generation)
                {
                    request.defer();
                }
                return;
            }
            request.defer();
            s->owner->animation_->restart(*current, goal);
        },
        [weak = std::weak_ptr<state>{s}] {
            if (auto s = weak.lock(); s && s->owner)
            {
                ++s->generation;
                s->owner->animation_->stop();
            }
        });
    // If any subsequent allocation fails, revoke the installed interceptor.
    struct registration_rollback
    {
        std::shared_ptr<state> s;
        bool committed{};
        ~registration_rollback()
        {
            if (!committed)
            {
                s->owner = nullptr;
                s->publication.reset();
            }
        }
    } rollback{s};
    animation_->set_output([weak = std::weak_ptr<state>{s}](unit sample) {
        if (auto s = weak.lock())
        {
            s->publication.publish(sample);
        }
    });
    enabled.value_changed() += [s] {
        if (!s->owner || *s->owner->enabled)
        {
            return;
        }
        const auto generation = ++s->generation;
        s->owner->animation_->stop();
        if (!s->owner || s->generation != generation)
        {
            return;
        }
        s->publication.publish(*s->target);
    };
    rollback.committed = true;
}

behavior::~behavior()
{
    state_->owner = nullptr;
    ++state_->generation;
    state_->publication.reset();
    // The animator destructor unregisters silently. Do not emit running
    // changes into a partially destroyed owner.
}

const property<unit>& behavior::target_value() const
{
    return state_->target;
}
bool behavior::attached() const
{
    return state_->publication.valid();
}

void behavior::detach()
{
    auto s = state_;
    const auto generation = ++s->generation;
    animation_->stop();
    if (!s->owner || s->generation != generation)
    {
        return;
    }
    const unit target = *s->target;
    s->publication.publish(target);
    if (s->owner && s->generation == generation)
    {
        s->publication.reset();
    }
}

} // namespace circle
