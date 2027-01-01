#include <circle/animation_driver.hpp>

#include <circle/application.hpp>
#include <circle/number_animation.hpp>
#include <circle/runtime.hpp>
#include <circle/timer.hpp>

#include <algorithm>
#include <chrono>
#include <limits>
#include <optional>
#include <stdexcept>

namespace circle {

// --- animation_driver base ---

animation_driver::~animation_driver()
{
    for (auto& tick : animations_)
    {
        tick->active = false;
    }
}

animation_driver& animation_driver::instance()
{
    return runtime::current_required().animation_driver();
}

void animation_driver::advance(int delta_ms)
{
    const auto epoch = ++epoch_;
    const auto count = animations_.size();
    ++advance_depth_;
    try
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            // Slots may append/reallocate the vector. Keep only this record,
            // not a reference or iterator into the vector, across callbacks.
            auto tick = animations_[i];
            if (tick->active && tick->eligible_tick <= epoch)
            {
                tick->advance(delta_ms);
            }
        }
    }
    catch (...)
    {
        --advance_depth_;
        compact();
        throw;
    }
    --advance_depth_;
    compact();
}

void animation_driver::add(const std::shared_ptr<animation_tick>& tick)
{
    const bool was_empty = !running();
    if (std::find(animations_.begin(), animations_.end(), tick) ==
        animations_.end())
    {
        animations_.push_back(tick);
    }
    tick->active = true;
    reschedule(tick);
    ++active_count_;
    if (was_empty)
    {
        started();
        running_changed(true);
    }
}

void animation_driver::remove(const std::shared_ptr<animation_tick>& tick)
{
    if (!tick->active)
    {
        return;
    }
    tick->active = false;
    --active_count_;
    compact();
    if (!running())
    {
        stopped();
        running_changed(false);
    }
}

void animation_driver::reschedule(const std::shared_ptr<animation_tick>& tick)
{
    tick->eligible_tick = epoch_ + 1;
}

void animation_driver::compact()
{
    if (!advance_depth_)
    {
        animations_.erase(
            std::remove_if(animations_.begin(), animations_.end(),
                           [](const auto& tick) { return !tick->active; }),
            animations_.end());
    }
}
void manual_animation_driver::tick(std::chrono::milliseconds delta)
{
    const auto count = std::clamp<std::int64_t>(
        delta.count(), 0, std::numeric_limits<int>::max());
    advance(static_cast<int>(count));
}


// --- timer_driver ---

namespace {

class timer_driver : public animation_driver
{
public:
    timer_driver() : tick_timer_{make_ptr<timer>()}
    {
        tick_timer_->interval = 16;
        tick_timer_->repeat = true;
        tick_timer_->triggered.connect([this] { tick(); });
    }

protected:
    void started() override
    {
        last_tick_ = std::chrono::steady_clock::now();
        tick_timer_->start();
    }

    void stopped() override { tick_timer_->stop(); }

private:
    void tick()
    {
        const auto now = std::chrono::steady_clock::now();
        const int delta = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now -
                                                                  last_tick_)
                .count());
        last_tick_ = now;
        advance(delta);
    }

    circle::ptr<timer> tick_timer_;
    std::chrono::steady_clock::time_point last_tick_;
};

} // namespace

std::unique_ptr<animation_driver> make_timer_driver()
{
    return std::make_unique<timer_driver>();
}

// --- vsync_driver ---

namespace {

class vsync_driver : public animation_driver
{
public:
    vsync_driver() : application_{application::current()}
    {
        if (!application_)
        {
            throw std::logic_error("vsync driver requires circle::application");
        }
        application_->before_frame.connect([this] { tick(); });
    }

protected:
    void started() override
    {
        last_tick_ = std::chrono::steady_clock::now();
        application_->set_vsync(true);
        frames_.emplace(application_->request_continuous_frames());
    }

    void stopped() override
    {
        frames_.reset();
        application_->set_vsync(false);
    }

private:
    void tick()
    {
        if (!running())
        {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        const int delta = static_cast<int>(
            std::chrono::duration_cast<std::chrono::milliseconds>(now -
                                                                  last_tick_)
                .count());
        last_tick_ = now;
        advance(delta);
    }

    std::chrono::steady_clock::time_point last_tick_;
    std::optional<continuous_render_token> frames_;
    circle::application* application_{};
};

} // namespace

std::unique_ptr<animation_driver> make_vsync_driver()
{
    return std::make_unique<vsync_driver>();
}

} // namespace circle
