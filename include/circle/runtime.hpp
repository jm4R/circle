#pragma once

#include <circle/export.hpp>

#include <circle/fwd.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/utils/font_database.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

namespace circle {

class CIRCLE_API runtime_activation
{
public:
    explicit runtime_activation(circle::runtime& value);
    ~runtime_activation();

    runtime_activation(const runtime_activation&) = delete;
    runtime_activation& operator=(const runtime_activation&) = delete;

private:
    circle::runtime* previous_{};
};

class CIRCLE_API continuous_render_token
{
public:
    continuous_render_token() = default;
    continuous_render_token(const continuous_render_token&) = delete;
    continuous_render_token& operator=(const continuous_render_token&) = delete;
    continuous_render_token(continuous_render_token&& other) noexcept;
    continuous_render_token& operator=(continuous_render_token&& other) noexcept;
    ~continuous_render_token();

    explicit operator bool() const { return owner_ != nullptr; }
    void reset();

private:
    explicit continuous_render_token(circle::runtime& owner);
    circle::runtime* owner_{};

    friend class runtime;
};

struct runtime_step_result
{
    bool continuous_frames{};
    std::optional<std::chrono::milliseconds> next_timer;
};

// Platform-neutral services and clock for one Circle object graph. A runtime
// is bound to its construction thread. Circle objects must not outlive their
// runtime. Multiple runtimes may coexist; runtime_activation temporarily
// selects the one used by compatibility construction APIs.
class CIRCLE_API runtime
{
public:
    runtime();
    virtual ~runtime();

    runtime(const runtime&) = delete;
    runtime& operator=(const runtime&) = delete;

    static runtime* current();
    static runtime& current_required();

    font_database& fonts();
    const font_database& fonts() const;

    void install_animation_driver(std::unique_ptr<animation_driver> driver);
    circle::animation_driver& animation_driver();

    // Accepts any precision; sub-millisecond remainders carry over to the
    // next call, so hosts can pass raw clock differences.
    runtime_step_result advance(std::chrono::nanoseconds delta);
    runtime_step_result state() const;

    continuous_render_token request_continuous_frames();
    bool continuous_frames_requested() const;

    signal<> wake_requested;
    signal<bool> continuous_render_changed;

    void require_owner_thread() const;

private:
    static runtime* set_current_for_test(runtime* value);
    struct impl;
    std::unique_ptr<impl> impl_;

    void release_continuous_frames();
    std::uint64_t start_timer(timer& owner, unsigned interval, bool repeat);
    void stop_timer(timer& owner);
    void register_shortcut(tracking_ptr<shortcut> value);
    void unregister_shortcut(shortcut* value);
    bool dispatch_shortcut(scene& owner, key_event& event);
    void detach_shortcuts(scene& owner);
    void notify_wake();

    friend class continuous_render_token;
    friend class runtime_activation;
    friend class scene;
    friend class shortcut;
    friend class timer;
    friend struct runtime_test_access;
};

} // namespace circle
