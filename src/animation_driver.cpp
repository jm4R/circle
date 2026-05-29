#include <circle/animation_driver.hpp>

#include <circle/application.hpp>
#include <circle/number_animation.hpp>
#include <circle/timer.hpp>

#include <algorithm>
#include <chrono>

namespace circle {

// --- animation_driver base ---

animation_driver::~animation_driver() = default;

animation_driver& animation_driver::instance()
{
    assert(app);
    return app->animation_driver();
}

void animation_driver::advance(int delta_ms)
{
    for (auto& anim : animations_)
    {
        if (anim)
        {
            anim->advance(delta_ms);
        }
    }

    const bool was_running = !animations_.empty();
    animations_.erase(
        std::remove_if(animations_.begin(), animations_.end(),
                       [](const auto& p) { return !p || !*p->running; }),
        animations_.end());

    if (was_running && animations_.empty())
    {
        stopped();
    }
}

void animation_driver::add(tracking_ptr<number_animation> anim)
{
    const bool was_empty = animations_.empty();
    animations_.push_back(std::move(anim));
    if (was_empty)
    {
        started();
    }
}

void animation_driver::remove(number_animation* anim)
{
    for (auto& p : animations_)
    {
        if (p.get() == anim)
        {
            p = {};
            break;
        }
    }
}

// --- timer_driver ---

namespace {

class timer_driver : public animation_driver
{
public:
    timer_driver()
        : tick_timer_{make_ptr<timer>()}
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
    vsync_driver()
    {
        assert(app);
        app->before_frame.connect([this] { tick(); });
    }

protected:
    void started() override
    {
        last_tick_ = std::chrono::steady_clock::now();
        app->set_vsync(true);
        app->request_continuous_render();
    }

    void stopped() override
    {
        app->release_continuous_render();
        app->set_vsync(false);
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
};

} // namespace

std::unique_ptr<animation_driver> make_vsync_driver()
{
    return std::make_unique<vsync_driver>();
}

} // namespace circle
