#pragma once

#include <circle/number_animation.hpp>
#include <memory>

namespace circle {

// Owns the supplied animator without copying its configuration or identity.
class behavior
{
public:
    behavior(property<unit>& target, ptr<number_animation> animation);
    ~behavior();
    behavior(const behavior&) = delete;
    behavior& operator=(const behavior&) = delete;

    property<bool> enabled{true};
    number_animation& animation() { return *animation_; }
    const property<bool>& running() const { return animation_->running; }
    const property<unit>& target_value() const;
    bool attached() const;
    void detach();

private:
    struct state;
    ptr<number_animation> animation_;
    std::shared_ptr<state> state_;
};

} // namespace circle
