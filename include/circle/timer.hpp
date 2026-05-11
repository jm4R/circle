#pragma once

#include <circle/object.hpp>
#include <circle/utils/gfx.hpp>

#include <circle/reactive/signal.hpp>

#include <atomic>

namespace circle {

class timer : public object
{
public: /*properties*/
    property<unsigned> interval;
    property<bool> repeat;
    property<bool> running;
    property<bool> triggered_on_start;

    signal<> triggered;

public:
    explicit timer();
    ~timer();

    void start();
    void stop();

protected:
    void on_event(const event& ev) override;

private:
    static std::uint32_t sdl_callback(void* p, gfx::timer_id id,
                                      std::uint32_t ms);
    void post_triggered();

private:
    std::atomic<bool> atomic_repeat_{false};
    std::atomic<unsigned> atomic_interval_{0};
    gfx::timer_id id_{};
};
} // namespace circle