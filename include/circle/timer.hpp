#pragma once

#include <circle/export.hpp>

#include <circle/object.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>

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

    void start();
    void stop();

private:
    void fire(std::uint64_t id);

    circle::runtime* runtime_{};
    std::uint64_t id_{};

    friend class runtime;
};
} // namespace circle