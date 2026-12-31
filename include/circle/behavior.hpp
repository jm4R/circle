#pragma once

#include <circle/export.hpp>

#include <circle/number_animation.hpp>
#include <circle/object.hpp>
#include <circle/property_animation.hpp>
#include <circle/reactive/property.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace circle {

// The part of a Behavior that does not depend on the property type.
class CIRCLE_API behavior_base
{
public:
    virtual ~behavior_base();
    behavior_base(const behavior_base&) = delete;
    behavior_base& operator=(const behavior_base&) = delete;

protected:
    behavior_base();

    // The behavior state of each animated property on this thread. It lives in
    // the library, so that every module sees the same one.
    static void register_state(const void* property,
                               const std::shared_ptr<void>& state);
    static void unregister_state(const void* property, const void* state);
    static std::shared_ptr<void> find_state(const void* property);
};

// Owns the supplied animation without copying its configuration or identity.
// The animation is a number_animation for property<unit> and a
// property_animation<T> for any other type.
template <typename T>
class behavior final : public behavior_base
{
public:
    using animation_type = typename detail::behavior_animation<T>::type;

    behavior(property<T>& target, ptr<animation_type> animation);
    ~behavior() override;

    property<bool> enabled{true};
    animation_type& animation() { return *animation_; }
    const property_view<bool>& running() const { return state_->running_view; }
    const property_view<T>& target_value() const { return state_->target_view; }
    bool attached() const
    {
        return !state_->detached && state_->publication.valid();
    }
    void detach();

    // The value a Behavior of the property is heading for, if it has one.
    static std::optional<T> target_of(const property<T>& target);

private:
    friend class transition;
    static interceptor_handle<T> suspend(property<T>& target,
                                         std::function<void(T)> requested,
                                         std::function<void()>& resume,
                                         T& original);
    struct state;
    static bool same(const T& left, const T& right)
    {
        if constexpr (std::equality_comparable<T>)
        {
            return left == right;
        }
        else
        {
            return false;
        }
    }
    static void request(const std::shared_ptr<state>& s,
                        change_request<T>& request);

    ptr<animation_type> animation_;
    std::shared_ptr<state> state_;
};

template <typename T>
struct behavior<T>::state
{
    explicit state(const property<bool>& running) : running_view{running} {}

    behavior* owner{};
    interceptor_handle<T> publication;
    readonly_property<T, behavior> target;
    const property_view<T> target_view = target;
    const property_view<bool> running_view;
    std::uint64_t generation{};
    property<T>* source{};
    scoped_connection moved;
    std::function<void(T)> override_request;
    bool detached{};
};

template <typename T>
std::optional<T> behavior<T>::target_of(const property<T>& target)
{
    const auto s = std::static_pointer_cast<state>(find_state(&target));
    return s ? std::optional<T>{*s->target} : std::nullopt;
}

template <typename T>
interceptor_handle<T>
    behavior<T>::suspend(property<T>& target, std::function<void(T)> requested,
                         std::function<void()>& resume, T& original)
{
    const auto s = std::static_pointer_cast<state>(find_state(&target));
    if (!s || !s->owner || !s->publication.valid())
    {
        return {};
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

template <typename T>
void behavior<T>::request(const std::shared_ptr<state>& s,
                          change_request<T>& request)
{
    const T goal = request.value();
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
    if (same(*s->target, goal))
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
        same(*current, goal))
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
}

template <typename T>
behavior<T>::behavior(property<T>& target, ptr<animation_type> animation)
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
        [weak = std::weak_ptr<state>{s}](property<T>& value) {
            if (auto s = weak.lock())
            {
                unregister_state(s->source, s.get());
                s->source = &value;
                if (!s->detached)
                {
                    register_state(s->source, s);
                }
            }
        });
    s->target.set(*target);
    s->publication = target.intercept(
        [weak = std::weak_ptr<state>{s}](change_request<T>& value) {
            if (auto s = weak.lock())
            {
                request(s, value);
            }
        },
        [weak = std::weak_ptr<state>{s}] {
            auto s = weak.lock();
            if (!s)
            {
                return;
            }
            unregister_state(s->source, s.get());
            if (s->owner)
            {
                ++s->generation;
                s->owner->animation_->stop();
            }
        });
    // If any subsequent allocation fails, revoke the installed interceptor.
    struct rollback_guard
    {
        std::shared_ptr<state> s;
        bool committed{};
        ~rollback_guard()
        {
            if (!committed)
            {
                s->owner = nullptr;
                s->publication.reset();
            }
        }
    } rollback{s};
    animation_->set_output([weak = std::weak_ptr<state>{s}](const T& sample) {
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
    register_state(s->source, s);
    rollback.committed = true;
}

template <typename T>
behavior<T>::~behavior()
{
    state_->owner = nullptr;
    ++state_->generation;
    unregister_state(state_->source, state_.get());
    if (!state_->override_request)
    {
        state_->publication.reset();
    }
    // The animator destructor unregisters silently. Do not emit running
    // changes into a partially destroyed owner.
}

template <typename T>
void behavior<T>::detach()
{
    auto s = state_;
    const auto generation = ++s->generation;
    animation_->stop();
    if (!s->owner || s->generation != generation)
    {
        return;
    }
    s->detached = true;
    unregister_state(s->source, s.get());
    if (s->override_request)
    {
        return;
    }
    const T target = *s->target;
    s->publication.publish(target);
    if (s->owner && s->generation == generation)
    {
        s->publication.reset();
    }
}

template <typename T>
behavior<T>& object::behavior_on(
    property<T>& target,
    ptr<typename detail::behavior_animation<T>::type> animation)
{
    auto value = std::make_unique<behavior<T>>(target, std::move(animation));
    auto& result = *value;
    behaviors_.push_back(std::move(value));
    return result;
}

} // namespace circle
