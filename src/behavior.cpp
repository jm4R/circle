#include <algorithm>
#include <circle/behavior.hpp>
#include <cstdint>
#include <stdexcept>

namespace circle {

struct behavior::state
{
    explicit state(const property<bool>& running) : running_view{running} {}

    behavior* owner{};
    interceptor_handle<unit> publication;
    read_only_property<unit, behavior> target;
    const property_view<unit> target_view = target;
    const property_view<bool> running_view;
    std::uint64_t generation{};
    property<unit>* source{};
    scoped_connection moved;
    std::function<void(unit)> override_request;
    bool detached{};
};

std::vector<std::weak_ptr<behavior::state>>& behavior::registrations()
{
    static thread_local std::vector<std::weak_ptr<state>> values;
    values.erase(
        std::remove_if(values.begin(), values.end(),
                       [](const auto& value) { return value.expired(); }),
        values.end());
    return values;
}

interceptor_handle<unit> behavior::suspend(property<unit>& target,
                                           std::function<void(unit)> requested,
                                           std::function<void()>& resume,
                                           unit& original)
{
    for (auto& weak : registrations())
    {
        auto s = weak.lock();
        if (!s || !s->owner || s->detached || s->source != &target ||
            !s->publication.valid())
        {
            continue;
        }
        if (s->override_request)
        {
            throw std::logic_error("a property already has a transition");
        }
        original = *s->target;
        s->owner->animation_->stop();
        if (!s->owner)
        {
            return {};
        }
        s->override_request = std::move(requested);
        resume = [s] {
            s->override_request = {};
            if (!s->owner || s->detached)
            {
                s->publication.reset();
            }
        };
        return s->publication;
    }
    return {};
}

behavior::behavior(property<unit>& target, ptr<number_animation> animation)
    : animation_{std::move(animation)},
      state_{animation_ ? std::make_shared<state>(animation_->running)
                        : nullptr}
{
    if (!animation_ || *animation_->running || animation_->has_target())
    {
        throw std::logic_error("Behavior requires an idle, unbound animator");
    }
    auto s = state_;
    s->owner = this;
    s->source = &target;
    s->moved = target.moved().connect(
        [weak = std::weak_ptr{s}](property<unit>& value) {
            if (auto s = weak.lock())
            {
                s->source = &value;
            }
        });
    s->target.set(*target);
    s->publication = target.intercept(
        [weak = std::weak_ptr<state>{s}](change_request<unit>& request) {
            auto s = weak.lock();
            if (!s)
            {
                return;
            }
            const unit goal = request.value();
            if (auto notify = s->override_request)
            {
                request.defer();
                s->target.set(goal);
                notify(goal);
                return;
            }
            if (!s->owner || s->detached)
            {
                return;
            }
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
            s->target.set(goal);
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
        if (!s->owner || *s->owner->enabled || s->override_request)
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
    registrations().push_back(s);
    rollback.committed = true;
}

behavior::~behavior()
{
    state_->owner = nullptr;
    ++state_->generation;
    if (!state_->override_request)
    {
        state_->publication.reset();
    }
    // The animator destructor unregisters silently. Do not emit running
    // changes into a partially destroyed owner.
}

const property_view<bool>& behavior::running() const
{
    return state_->running_view;
}

const property_view<unit>& behavior::target_value() const
{
    return state_->target_view;
}

bool behavior::attached() const
{
    return !state_->detached && state_->publication.valid();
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
    s->detached = true;
    if (s->override_request)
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
