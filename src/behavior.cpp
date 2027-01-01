#include <circle/behavior.hpp>

#include <unordered_map>

namespace circle {

namespace {

// Trivial, so it can still be read by objects destroyed after the registry.
thread_local bool registry_destroyed{};

struct behavior_registry
{
    std::unordered_map<const void*, std::weak_ptr<void>> states;
    ~behavior_registry() { registry_destroyed = true; }
};

behavior_registry* registry()
{
    if (registry_destroyed)
    {
        return nullptr;
    }
    static thread_local behavior_registry value;
    return &value;
}

} // namespace

behavior_base::behavior_base() = default;
behavior_base::~behavior_base() = default;

void behavior_base::register_state(const void* property,
                                   const std::shared_ptr<void>& state)
{
    if (auto* known = registry())
    {
        known->states[property] = state;
    }
}

void behavior_base::unregister_state(const void* property, const void* state)
{
    auto* known = registry();
    if (!known)
    {
        return;
    }
    const auto found = known->states.find(property);
    if (found != known->states.end() &&
        (found->second.expired() || found->second.lock().get() == state))
    {
        known->states.erase(found);
    }
}

std::shared_ptr<void> behavior_base::find_state(const void* property)
{
    auto* known = registry();
    if (!known)
    {
        return {};
    }
    const auto found = known->states.find(property);
    return found == known->states.end() ? nullptr : found->second.lock();
}

} // namespace circle
