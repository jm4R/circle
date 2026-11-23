#pragma once

#include <circle/export.hpp>

#include <circle/object.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>
#include <memory>

namespace circle {

class CIRCLE_API timer : public object
{
public: /*properties*/
    property<unsigned> interval;
    property<bool> repeat;
    property<bool> running;
    property<bool> triggered_on_start;

    signal<> triggered;

public:
    timer();
    explicit timer(circle::runtime& owner);
    ~timer();

    // Like QML Timer, `running` is the control: start() and stop() assign it,
    // start() has no effect on a running timer and restart() always begins a
    // new interval. Changing interval or repeat while running restarts it.
    void start();
    void stop();
    void restart();

private:
    void fire(std::uint64_t id);
    void schedule(bool first_tick);
    void unschedule();

    circle::runtime* runtime_{};
    std::weak_ptr<const void> runtime_lifetime_;
    std::uint64_t id_{};

    friend class runtime;
};
} // namespace circle