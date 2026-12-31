#pragma once

#include <circle/export.hpp>

#include <circle/background_task.hpp>
#include <circle/fwd.hpp>
#include <circle/image_cache.hpp>
#include <circle/reactive/ptr.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/utils/font_database.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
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
    continuous_render_token&
        operator=(continuous_render_token&& other) noexcept;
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
    // Decoded images shared by this runtime's Image items.
    circle::image_cache& images();

    void install_animation_driver(std::unique_ptr<animation_driver> driver);
    circle::animation_driver& animation_driver();

    // Accepts any precision; sub-millisecond remainders carry over to the
    // next call, so hosts can pass raw clock differences.
    runtime_step_result advance(std::chrono::nanoseconds delta);
    runtime_step_result state() const;

    continuous_render_token request_continuous_frames();
    bool continuous_frames_requested() const;

    // Runs `work` on a shared worker thread, then `completion` on this
    // runtime's owner thread during advance(). Work must not touch items,
    // properties or other owner-thread state; pass results through captured
    // shared state. Without threads (single-threaded WebAssembly) the work
    // runs on the owner thread during the next advance(). A runtime that is
    // destroyed first never runs pending completions.
    task_handle
        run_in_background(std::function<void(const task_cancellation&)> work,
                          std::function<void()> completion);
    std::size_t pending_background_tasks() const;
    // Calls `task` on the owner thread during a later advance(). Unlike the
    // other members it may be called from any thread while the runtime exists.
    // Tasks run in the order of the calls. Items and properties, including
    // tracking_ptr copies, still belong to the owner thread.
    void post(std::function<void()> task);
    // post() for threads that may outlive the runtime: copies of the returned
    // function drop the task once the runtime is gone.
    std::function<void(std::function<void()>)> poster() const;
    // Called, possibly from other threads, when a completion or posted task is
    // ready, so a host blocked waiting for events can wake and call advance().
    // application installs one; embedded hosts that sleep should too.
    void set_background_wake(std::function<void()> wake);

    signal<> wake_requested;
    signal<bool> continuous_render_changed;

    void require_owner_thread() const;

private:
    static runtime* set_current_for_test(runtime* value);
    struct impl;
    std::unique_ptr<impl> impl_;

    void release_continuous_frames();
    // Expires when this runtime is destroyed.
    std::weak_ptr<const void> lifetime() const;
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
