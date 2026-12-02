#include <circle/animation_group.hpp>

#include <circle/animation_driver.hpp>
#include <circle/parallel_animation.hpp>
#include <circle/runtime.hpp>
#include <circle/sequential_animation.hpp>

#include <algorithm>
#include <exception>
#include <limits>
#include <stdexcept>

namespace circle {
namespace {
constexpr auto infinite_time = std::numeric_limits<std::int64_t>::max();

std::int64_t sum_time(std::int64_t a, std::int64_t b)
{
    return a > infinite_time - b ? infinite_time : a + b;
}

std::int64_t loop_time(std::int64_t duration, int loops)
{
    if (!duration || !loops)
    {
        return 0;
    }
    if (loops < 0 || duration > infinite_time / loops)
    {
        return infinite_time;
    }
    return duration * loops;
}
} // namespace

struct animation_group::state
{
    animation_group* owner{};
    animation_driver* driver{};
    std::shared_ptr<animation_tick> tick;
    std::vector<ptr<animation>> children;
    std::uint64_t generation{};
    std::size_t index{};
    int loop{};
    bool parallel{};
    bool cycle_pending{};
};

animation_group::animation_group(bool parallel)
    : state_{std::make_shared<state>()}
{
    state_->owner = this;
    state_->parallel = parallel;
    if (auto* owner = runtime::current())
    {
        state_->driver = &owner->animation_driver();
    }
    running.value_changed() += [s = state_] {
        if (!s->owner)
        {
            return;
        }
        if (*s->owner->running)
        {
            try
            {
                s->owner->require_start_permission();
                s->owner->begin();
            }
            catch (...)
            {
                if (s->owner)
                {
                    s->owner->stop();
                }
                throw;
            }
        }
        else
        {
            cancel(s);
        }
    };
}

animation_group::animation_group(circle::runtime& owner, bool parallel)
    : animation_group{parallel}
{
    state_->driver = &owner.animation_driver();
}

animation_group::~animation_group()
{
    auto s = state_;
    s->owner = nullptr;
    ++s->generation;
    if (s->tick && s->tick->active)
    {
        s->driver->remove(s->tick);
    }
    for (auto& child : s->children)
    {
        try
        {
            child->stop();
        }
        catch (...)
        {
        }
    }
    s->children.clear();
}

void animation_group::start()
{
    running = true;
}
void animation_group::stop()
{
    completed_ = false;
    running = false;
}

void animation_group::append(ptr<animation> child)
{
    if (*running || !child || child.get() == this || child->managed_ ||
        *child->running)
    {
        throw std::logic_error("append requires a stopped ungrouped animation");
    }
    for (animation* ancestor = this; ancestor;
         ancestor = ancestor->group_.get())
    {
        if (ancestor == child.get())
        {
            throw std::logic_error(
                "animation groups cannot contain an ancestor");
        }
    }
    state_->children.push_back(std::move(child));
    state_->children.back()->managed_ = true;
    state_->children.back()->group_ = tracking_from(this);
}

void animation_group::clear()
{
    if (*running)
    {
        throw std::logic_error("cannot clear a running animation group");
    }
    state_->children.clear();
}

std::vector<tracking_ptr<animation>> animation_group::animations() const
{
    std::vector<tracking_ptr<animation>> result;
    result.reserve(state_->children.size());
    for (const auto& child : state_->children)
    {
        result.emplace_back(tracking_from(child.get()));
    }
    return result;
}

bool animation_group::current(const std::shared_ptr<state>& s,
                              std::uint64_t generation)
{
    return s->owner && s->generation == generation && *s->owner->running;
}

void animation_group::cancel(const std::shared_ptr<state>& s)
{
    const auto generation = ++s->generation;
    if (s->tick && s->tick->active)
    {
        s->driver->remove(s->tick);
    }
    std::exception_ptr failure;
    for (std::size_t i = 0; i < s->children.size(); ++i)
    {
        if (!s->owner || s->generation != generation)
        {
            return;
        }
        auto child = tracking_from(s->children[i].get());
        if (*child->running)
        {
            try
            {
                child->stop();
            }
            catch (...)
            {
                if (!failure)
                {
                    failure = std::current_exception();
                }
            }
        }
    }
    if (failure)
    {
        std::rethrow_exception(failure);
    }
}

void animation_group::finish(const std::shared_ptr<state>& s)
{
    const auto generation = s->generation;
    s->owner->running = false;
    if (s->owner && s->generation == generation + 1 && !*s->owner->running)
    {
        s->owner->completed_ = true;
        s->owner->finished();
    }
}

bool animation_group::start_next(const std::shared_ptr<state>& s,
                                 std::uint64_t generation)
{
    while (current(s, generation) && s->index < s->children.size())
    {
        auto child = tracking_from(s->children[s->index].get());
        child->start_managed();
        if (!current(s, generation) || !child)
        {
            return false;
        }
        if (*child->running)
        {
            return true;
        }
        if (!child->completed_)
        {
            s->owner->stop();
            return false;
        }
        ++s->index;
    }
    return current(s, generation);
}

bool animation_group::start_cycle(const std::shared_ptr<state>& s,
                                  std::uint64_t generation)
{
    s->index = 0;
    if (!s->parallel)
    {
        return start_next(s, generation);
    }
    for (std::size_t i = 0; i < s->children.size(); ++i)
    {
        auto child = tracking_from(s->children[i].get());
        child->start_managed();
        if (!current(s, generation) || !child)
        {
            return false;
        }
        if (!*child->running && !child->completed_)
        {
            s->owner->stop();
            return false;
        }
    }
    return true;
}

void animation_group::begin()
{
    auto s = state_;
    completed_ = false;
    const auto generation = ++s->generation;
    for (std::size_t i = 0; i < s->children.size(); ++i)
    {
        auto child = tracking_from(s->children[i].get());
        if (*child->running)
        {
            child->stop();
        }
        if (!current(s, generation))
        {
            return;
        }
    }
    s->loop = 0;
    s->cycle_pending = false;
    if (!*loops && !managed_)
    {
        return;
    }
    if (s->children.empty() || !*loops)
    {
        finish(s);
        return;
    }
    if (!start_cycle(s, generation))
    {
        return;
    }
    advance(s, 0);
    if (!current(s, generation) || managed_)
    {
        return;
    }
    if (!s->driver)
    {
        throw std::logic_error(
            "animation_group requires an active or explicit runtime");
    }
    if (!s->tick)
    {
        s->tick = std::make_shared<animation_tick>();
        s->tick->active = false;
        s->tick->advance = [weak = std::weak_ptr<state>{s}](int delta) {
            if (auto s = weak.lock(); s && s->owner)
            {
                try
                {
                    advance(s, delta);
                }
                catch (...)
                {
                    if (s->owner)
                    {
                        s->owner->stop();
                    }
                    throw;
                }
            }
        };
    }
    if (s->tick->active)
    {
        s->driver->reschedule(s->tick);
    }
    else
    {
        s->driver->add(s->tick);
    }
}

void animation_group::advance(const std::shared_ptr<state>& s, int delta_ms)
{
    const auto generation = s->generation;
    int budget = std::max(0, delta_ms);
    if (s->cycle_pending && current(s, generation))
    {
        s->cycle_pending = false;
        if (!start_cycle(s, generation))
        {
            return;
        }
    }
    while (current(s, generation))
    {
        int step{};
        if (s->parallel)
        {
            std::int64_t remaining{};
            for (const auto& child : s->children)
            {
                if (!*child->running && !child->completed_)
                {
                    s->owner->stop();
                    return;
                }
                if (*child->running)
                {
                    remaining = std::max(remaining, child->remaining_time());
                }
            }
            step = static_cast<int>(std::min<std::int64_t>(budget, remaining));
            if (remaining && !step)
            {
                return;
            }
            for (std::size_t i = 0; i < s->children.size(); ++i)
            {
                auto child = tracking_from(s->children[i].get());
                if (*child->running)
                {
                    child->advance_managed(step);
                }
                if (!current(s, generation))
                {
                    return;
                }
                if (!child || (!*child->running && !child->completed_))
                {
                    s->owner->stop();
                    return;
                }
            }
            if (std::any_of(s->children.begin(), s->children.end(),
                            [](const auto& child) { return *child->running; }))
            {
                return;
            }
        }
        else if (s->index < s->children.size())
        {
            auto child = tracking_from(s->children[s->index].get());
            if (*child->running)
            {
                step = static_cast<int>(
                    std::min<std::int64_t>(budget, child->remaining_time()));
                if (!step && child->remaining_time())
                {
                    return;
                }
                child->advance_managed(step);
            }
            if (!current(s, generation))
            {
                return;
            }
            if (!child || (!*child->running && !child->completed_))
            {
                s->owner->stop();
                return;
            }
            if (*child->running)
            {
                return;
            }
            ++s->index;
            if (!start_next(s, generation))
            {
                return;
            }
            if (s->index < s->children.size())
            {
                budget -= step;
                if (!budget)
                {
                    return;
                }
                continue;
            }
        }
        budget -= step;
        ++s->loop;
        if (*s->owner->loops >= 0 && s->loop >= *s->owner->loops)
        {
            finish(s);
            return;
        }
        if (!step)
        {
            s->cycle_pending = true;
            return;
        }
        if (!start_cycle(s, generation) || !budget)
        {
            return;
        }
    }
}

std::int64_t animation_group::total_time() const
{
    std::int64_t duration{};
    for (const auto& child : state_->children)
    {
        duration = state_->parallel ? std::max(duration, child->total_time())
                                    : sum_time(duration, child->total_time());
    }
    return loop_time(duration, *loops);
}

std::int64_t animation_group::remaining_time() const
{
    auto s = state_;
    std::int64_t duration{}, remaining{};
    for (std::size_t i = 0; i < s->children.size(); ++i)
    {
        const auto& child = s->children[i];
        const auto total = child->total_time();
        duration =
            s->parallel ? std::max(duration, total) : sum_time(duration, total);
        if (s->parallel)
        {
            remaining = std::max(remaining,
                                 *child->running ? child->remaining_time() : 0);
        }
        else if (i == s->index)
        {
            remaining = sum_time(remaining, child->remaining_time());
        }
        else if (i > s->index)
        {
            remaining = sum_time(remaining, total);
        }
    }
    if (s->cycle_pending)
    {
        return loop_time(duration,
                         *loops < 0 ? -1 : std::max(0, *loops - s->loop));
    }
    return sum_time(
        remaining,
        loop_time(duration,
                  *loops < 0 ? -1 : std::max(0, *loops - s->loop - 1)));
}

void animation_group::advance_managed(int delta_ms)
{
    auto s = state_;
    advance(s, delta_ms);
}
} // namespace circle
