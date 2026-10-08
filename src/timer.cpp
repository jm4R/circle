#include <circle/timer.hpp>

#include <circle/runtime.hpp>

#include <algorithm>

namespace circle {

timer::timer() : timer{runtime::current_required()} {}

timer::timer(circle::runtime& owner) : runtime_{&owner} {}

timer::~timer()
{
    stop();
}

void timer::start()
{
    runtime_->require_owner_thread();
    runtime_->stop_timer(*this);
    running = true;
    if (triggered_on_start)
    {
        triggered();
        if (!running)
            return;
    }
    id_ = runtime_->start_timer(*this, std::max(1u, *interval), *repeat);
}

void timer::stop()
{
    runtime_->require_owner_thread();
    runtime_->stop_timer(*this);
    running = false;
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