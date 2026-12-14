#include <circle/timer.hpp>

#include <circle/runtime.hpp>

#include <algorithm>
#include <utility>

namespace circle {

timer::timer() : timer{runtime::current_required()} {}

timer::timer(circle::runtime& owner)
    : runtime_{&owner}, runtime_lifetime_{owner.lifetime()}
{
    running.value_changing() += [this](bool value) {
        if (value)
        {
            const std::weak_ptr<const void> lifetime = lifetime_;
            if (triggered_on_start)
            {
                queue_start_trigger();
            }
            if (!lifetime.expired() && running && !id_)
            {
                schedule();
            }
        }
        else
        {
            unschedule();
            // The new running value is visible before the timeout signal,
            // and its value_changed notification follows the timeout.
            if (std::exchange(completing_, false))
            {
                triggered();
            }
        }
    };
    const auto reschedule = [this] {
        if (running)
        {
            schedule();
        }
    };
    interval.value_changed() += reschedule;
    repeat.value_changed() += reschedule;
}

timer::~timer()
{
    unschedule();
}

void timer::start()
{
    runtime_->require_owner_thread();
    running.set_current_value(true);
}

void timer::stop()
{
    runtime_->require_owner_thread();
    running.set_current_value(false);
}

void timer::restart()
{
    runtime_->require_owner_thread();
    const std::weak_ptr<const void> lifetime = lifetime_;
    running.set_current_value(false);
    if (!lifetime.expired())
    {
        running.set_current_value(true);
    }
}

void timer::schedule()
{
    const std::weak_ptr<const void> lifetime = lifetime_;
    const auto id =
        runtime_->start_timer(*this, std::max(1u, *interval), *repeat);
    if (!lifetime.expired() && running)
    {
        id_ = id;
    }
}

void timer::queue_start_trigger()
{
    // Queue the first signal separately so it follows the running
    // notification and leaves the regular deadline at the start time.
    if (!start_trigger_)
    {
        start_trigger_ = std::make_unique<timer>(*runtime_);
        start_trigger_->interval = 1;
        start_trigger_->triggered += [this] {
            if (running && triggered_on_start)
            {
                triggered();
            }
        };
    }
    start_trigger_->start();
}

void timer::unschedule()
{
    // Like a QTimer outliving its application, a timer may outlive its
    // runtime; there is nothing left to unschedule then.
    if (runtime_lifetime_.expired())
    {
        return;
    }
    if (start_trigger_)
    {
        start_trigger_->stop();
    }
    runtime_->stop_timer(*this);
    id_ = {};
}

void timer::fire(std::uint64_t id)
{
    if (!running || id != id_)
    {
        return;
    }

    if (repeat)
    {
        triggered();
        return;
    }

    id_ = {};
    const std::weak_ptr<const void> lifetime = lifetime_;
    completing_ = true;
    running.set_current_value(false);
    if (!lifetime.expired() && std::exchange(completing_, false))
    {
        triggered();
    }
}

} // namespace circle
