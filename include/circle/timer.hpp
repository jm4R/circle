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
    property<unsigned> interval{1000};
    property<bool> repeat;
    property<bool> running;
    property<bool> triggered_on_start;

    signal<> triggered;

public:
    timer();
    explicit timer(circle::runtime& owner);
    ~timer();

    // start(), stop() and restart() preserve the binding on running.
    // start() leaves a running timer alone. restart() stops and starts it.
    // Changing interval or repeat while running resets the deadline.
    void start();
    void stop();
    void restart();

private:
    void fire(std::uint64_t id);
    void schedule();
    void queue_start_trigger();
    void unschedule();

    circle::runtime* runtime_{};
    std::weak_ptr<const void> runtime_lifetime_;
    std::shared_ptr<const void> lifetime_{std::make_shared<char>()};
    std::unique_ptr<timer> start_trigger_;
    std::uint64_t id_{};
    bool completing_{};

    friend class runtime;
};
} // namespace circle
