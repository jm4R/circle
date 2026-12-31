#pragma once

#include <circle/background_task.hpp>

#include <atomic>
#include <deque>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>

namespace circle::detail {

struct background_task_state
{
    std::atomic<bool> cancelled{false};
    std::atomic<bool> finished{false};
    std::function<void(const task_cancellation&)> work;
    std::function<void()> completion;
    std::exception_ptr error;
    // Only a completion, from runtime::post().
    bool posted{};
};

// Completed tasks of one runtime, filled by workers and drained on the
// runtime's owner thread. Closing it (runtime destruction) drops later
// results, so nothing publishes into a destroyed runtime.
class completion_queue
{
public:
    void push(std::shared_ptr<background_task_state> task);
    std::deque<std::shared_ptr<background_task_state>> take();
    bool empty() const;
    void close();
    void set_wake(std::function<void()> wake);

private:
    mutable std::mutex mutex_;
    std::deque<std::shared_ptr<background_task_state>> done_;
    std::function<void()> wake_;
    bool closed_{false};
};

// Runs the work of a task and hands it to its queue. Uses a shared pool of
// worker threads, or defers the work to the owner thread where threads are
// unavailable (then it runs when the queue is drained).
void submit_background_task(std::shared_ptr<background_task_state> task,
                            std::shared_ptr<completion_queue> queue);
bool background_threads_available();
// Runs deferred work on the owner thread where there are no workers; a no-op
// otherwise (workers already ran it).
void run_deferred_work(background_task_state& task);

} // namespace circle::detail
