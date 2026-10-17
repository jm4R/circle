#pragma once

#include <circle/export.hpp>

#include <atomic>
#include <functional>
#include <memory>

namespace circle {

namespace detail {
struct background_task_state;
}

// Read by background work to stop early after cancellation.
class CIRCLE_API task_cancellation
{
public:
    explicit task_cancellation(const std::atomic<bool>& flag) : flag_{flag} {}
    bool requested() const { return flag_.load(std::memory_order_acquire); }

private:
    const std::atomic<bool>& flag_;
};

// Handle of work submitted with runtime::run_in_background(). Cancelling
// prevents the completion from running; work already executing finishes
// but its result is discarded. Destroying the handle does not cancel.
class CIRCLE_API task_handle
{
public:
    task_handle() = default;

    void cancel();
    // True until the completion ran or the task was cancelled.
    bool pending() const;

private:
    explicit task_handle(std::shared_ptr<detail::background_task_state> state)
        : state_{std::move(state)}
    {
    }

    std::shared_ptr<detail::background_task_state> state_;

    friend class runtime;
};

} // namespace circle
