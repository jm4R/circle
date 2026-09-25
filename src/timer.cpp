#include <circle/timer.hpp>

#include <circle/application.hpp>
#include <circle/event.hpp>
#include <private/gfx.hpp>

#include <utility>

namespace circle {

timer::timer()
{
    assert(circle::app);
    circle::app->register_event_handler(tracking_from_this());
    interval.value_changed().connect(
        [this] { atomic_interval_.store(interval); });
    repeat.value_changed().connect([this] { atomic_repeat_.store(repeat); });
}

timer::~timer()
{
    if (circle::app)
        circle::app->unregister_event_handler(this);
    stop();
}

void timer::start()
{
    if (id_)
        gfx::stop_timer(id_);
    running = true;
    if (triggered_on_start)
        post_triggered();
    id_ = gfx::start_timer(interval, &timer::sdl_callback, this);
}

void timer::stop()
{
    running = false;
    gfx::stop_timer(id_);
    id_ = {};
}

void timer::on_event(const event& ev)
{
    if (!running || ev.type != event_type::timer || ev.timer.id != id_)
        return;

    if (!atomic_repeat_.load())
    {
        // SDL already dropped the expired timer; this only releases gfx's
        // bookkeeping of it.
        gfx::stop_timer(std::exchange(id_, {}));
        running = false;
    }
    triggered();
}

std::uint32_t timer::sdl_callback(void* p, gfx::timer_id, std::uint32_t)
{
    // timer thread
    auto* self = static_cast<timer*>(p);
    self->post_triggered();
    // safe: atomics only — no property access
    return self->atomic_repeat_.load() ? self->atomic_interval_.load()
                                       : std::uint32_t{0};
}

void timer::post_triggered()
{
    // timer thread
    event ev{};
    ev.type = event_type::timer;
    ev.timer = timer_event{id_};
    circle::app->post_event(ev);
}

} // namespace circle