#include <circle/timer.hpp>

#include <circle/runtime.hpp>

#include <algorithm>

namespace circle {

timer::timer() : timer{runtime::current_required()} {}

timer::timer(circle::runtime& owner)
    : runtime_{&owner}, runtime_lifetime_{owner.lifetime()}
{
    running.value_changed() += [this](bool value) {
        if (value)
        {
            schedule(true);
        }
        else
        {
            unschedule();
        }
    };
    const auto reschedule = [this] {
        if (running)
        {
            schedule(false);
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
    running = true;
}

void timer::stop()
{
    runtime_->require_owner_thread();
    running = false;
}

void timer::restart()
{
    runtime_->require_owner_thread();
    if (running)
    {
        schedule(true);
    }
    else
    {
        running = true;
    }
}

void timer::schedule(bool first_tick)
{
    runtime_->require_owner_thread();
    unschedule();
    if (first_tick && triggered_on_start)
    {
        triggered();
        if (!running || id_)
        {
            return;
        }
    }
    id_ = runtime_->start_timer(*this, std::max(1u, *interval), *repeat);
}

void timer::unschedule()
{
    // Like a QTimer outliving its application, a timer may outlive its
    // runtime; there is nothing left to unschedule then.
    if (runtime_lifetime_.expired())
    {
        return;
    }
    runtime_->stop_timer(*this);
    id_ = {};
}

void timer::fire(std::uint64_t id)
{
    if (!running || id != id_)
        return;

    if (!repeat)
    {
        id_ = {};
        running = false;
    }
    triggered();
}

} // namespace circle
