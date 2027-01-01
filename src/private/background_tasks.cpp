#include "private/background_tasks.hpp"

#include <algorithm>
#include <condition_variable>
#include <thread>
#include <utility>
#include <vector>

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
#    define CIRCLE_NO_BACKGROUND_THREADS
#endif

namespace circle::detail {

namespace {

void run_work(background_task_state& task)
{
    if (task.cancelled.load(std::memory_order_acquire))
    {
        return;
    }
    try
    {
        task.work(task_cancellation{task.cancelled});
    }
    catch (...)
    {
        task.error = std::current_exception();
    }
}

#ifndef CIRCLE_NO_BACKGROUND_THREADS

// Process-wide workers; joined when the library unloads.
class worker_pool
{
public:
    worker_pool() = default;

    ~worker_pool()
    {
        {
            std::lock_guard lock{mutex_};
            stopping_ = true;
        }
        wake_.notify_all();
        for (auto& worker : workers_)
        {
            worker.join();
        }
    }

    void submit(std::function<void()> job)
    {
        {
            std::lock_guard lock{mutex_};
            jobs_.push_back(std::move(job));
            const auto limit = static_cast<std::size_t>(
                std::clamp(std::thread::hardware_concurrency(), 1u, 4u));
            if (idle_ == 0 && workers_.size() < limit)
            {
                workers_.emplace_back([this] { run(); });
            }
        }
        wake_.notify_one();
    }

private:
    void run()
    {
        std::unique_lock lock{mutex_};
        for (;;)
        {
            ++idle_;
            wake_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
            --idle_;
            if (jobs_.empty())
            {
                return;
            }
            auto job = std::move(jobs_.front());
            jobs_.pop_front();
            lock.unlock();
            job();
            lock.lock();
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> jobs_;
    std::vector<std::thread> workers_;
    std::size_t idle_{};
    bool stopping_{false};
};

worker_pool& workers()
{
    static worker_pool value;
    return value;
}

#endif

} // namespace

void completion_queue::push(std::shared_ptr<background_task_state> task)
{
    std::function<void()> wake;
    {
        std::lock_guard lock{mutex_};
        if (closed_)
        {
            return;
        }
        done_.push_back(std::move(task));
        wake = wake_;
    }
    if (wake)
    {
        wake();
    }
}

std::deque<std::shared_ptr<background_task_state>> completion_queue::take()
{
    std::lock_guard lock{mutex_};
    return std::exchange(done_, {});
}

bool completion_queue::empty() const
{
    std::lock_guard lock{mutex_};
    return done_.empty();
}

void completion_queue::close()
{
    // Destroying captured state may push again.
    std::deque<std::shared_ptr<background_task_state>> dropped;
    std::lock_guard lock{mutex_};
    closed_ = true;
    dropped.swap(done_);
    wake_ = {};
}

void completion_queue::set_wake(std::function<void()> wake)
{
    std::lock_guard lock{mutex_};
    wake_ = std::move(wake);
}

bool background_threads_available()
{
#ifdef CIRCLE_NO_BACKGROUND_THREADS
    return false;
#else
    return true;
#endif
}

void submit_background_task(std::shared_ptr<background_task_state> task,
                            std::shared_ptr<completion_queue> queue)
{
#ifdef CIRCLE_NO_BACKGROUND_THREADS
    // The owner thread runs the work when it drains the queue.
    queue->push(std::move(task));
#else
    workers().submit([task = std::move(task), queue = std::move(queue)] {
        run_work(*task);
        queue->push(task);
    });
#endif
}

void run_deferred_work(background_task_state& task)
{
#ifdef CIRCLE_NO_BACKGROUND_THREADS
    run_work(task);
#else
    static_cast<void>(task);
#endif
}

} // namespace circle::detail
