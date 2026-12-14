#pragma once

#include <circle/export.hpp>

#include <circle/number_animation.hpp>
#include <circle/read_only_property.hpp>
#include <memory>

namespace circle {

// Owns the supplied animator without copying its configuration or identity.
class CIRCLE_API behavior
{
public:
    behavior(property<unit>& target, ptr<number_animation> animation);
    ~behavior();
    behavior(const behavior&) = delete;
    behavior& operator=(const behavior&) = delete;

    property<bool> enabled{true};
    number_animation& animation() { return *animation_; }
    const property_view<bool>& running() const;
    const read_only_property<unit, behavior>& target_value() const;
    bool attached() const;
    void detach();

private:
    friend class transition;
    static interceptor_handle<unit> suspend(property<unit>& target,
                                            std::function<void(unit)> requested,
                                            std::function<void()>& resume,
                                            unit& original);
    struct state;
    static std::vector<std::weak_ptr<state>>& registrations();
    ptr<number_animation> animation_;
    std::shared_ptr<state> state_;
};

} // namespace circle
