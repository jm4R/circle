#pragma once

#include <circle/export.hpp>

#include <circle/reactive/signal.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace circle {

class number_animation;

// Registration survives its owner during a tick, without retaining that owner.
struct animation_tick
{
    bool active{true};
    std::uint64_t eligible_tick{};
    std::function<void(int)> advance;
};

class CIRCLE_API animation_driver
{
public:
    virtual ~animation_driver();
    static animation_driver& instance();
    bool running() const { return active_count_ != 0; }
    signal<bool> running_changed;

protected:
    virtual void started() = 0;
    virtual void stopped() = 0;
    void advance(int delta_ms);

private:
    friend class runtime;
    friend class number_animation;
    friend class animation_group;
    void add(const std::shared_ptr<animation_tick>& tick);
    void remove(const std::shared_ptr<animation_tick>& tick);
    void reschedule(const std::shared_ptr<animation_tick>& tick);
    void compact();
    std::vector<std::shared_ptr<animation_tick>> animations_;
    std::size_t active_count_{};
    unsigned advance_depth_{};
    std::uint64_t epoch_{};
};

class CIRCLE_API manual_animation_driver final : public animation_driver
{
public:
    void tick(std::chrono::milliseconds delta);

protected:
    void started() override {}
    void stopped() override {}
};

CIRCLE_API std::unique_ptr<animation_driver> make_timer_driver();
CIRCLE_API std::unique_ptr<animation_driver> make_vsync_driver();

} // namespace circle
