#include <circle/runtime.hpp>

#include <circle/animation_driver.hpp>
#include <circle/event.hpp>
#include <circle/scene.hpp>
#include <circle/shortcut.hpp>
#include <circle/timer.hpp>

#include "private/background_tasks.hpp"
#include "private/standard_fonts/standard_fonts.hpp"

#include <circle/diagnostics.hpp>

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace circle {
namespace {
thread_local runtime* active_runtime{};
thread_local std::vector<runtime*> live_runtimes;
}

struct runtime::impl
{
    struct timer_record
    {
        timer* owner{};
        std::uint64_t id{};
        std::uint64_t deadline{};
        unsigned interval{};
        bool repeat{};
    };

    std::thread::id owner_thread{std::this_thread::get_id()};
    font_database fonts;
    circle::image_cache images;
    std::unique_ptr<circle::animation_driver> animation_driver;
    scoped_connection animation_running_connection;
    std::vector<tracking_ptr<shortcut>> shortcuts;
    std::vector<const shortcut*> previous_shortcut_matches;
    std::size_t ambiguous_shortcut_turn{};
    std::vector<timer_record> timers;
    std::shared_ptr<const void> lifetime{std::make_shared<char>()};
    std::uint64_t clock_ms{};
    std::chrono::nanoseconds clock_remainder{};
    std::uint64_t next_timer_id{1};
    unsigned continuous_tokens{};
    bool animation_continuous{};
    std::shared_ptr<detail::completion_queue> completions{
        std::make_shared<detail::completion_queue>()};
    std::size_t pending_tasks{};
};

continuous_render_token::continuous_render_token(runtime& owner)
    : owner_{&owner}
{
}

runtime_activation::runtime_activation(circle::runtime& value)
    : previous_{active_runtime}
{
    value.require_owner_thread();
    active_runtime = &value;
}

runtime_activation::~runtime_activation()
{
    active_runtime = previous_;
}

continuous_render_token::continuous_render_token(
    continuous_render_token&& other) noexcept
    : owner_{std::exchange(other.owner_, nullptr)}
{
}

continuous_render_token& continuous_render_token::operator=(
    continuous_render_token&& other) noexcept
{
    if (this != &other)
    {
        reset();
        owner_ = std::exchange(other.owner_, nullptr);
    }
    return *this;
}

continuous_render_token::~continuous_render_token()
{
    reset();
}

void continuous_render_token::reset()
{
    if (auto* owner = std::exchange(owner_, nullptr))
    {
        owner->release_continuous_frames();
    }
}

runtime::runtime() : impl_{std::make_unique<impl>()}
{
    live_runtimes.push_back(this);
    if (!active_runtime)
        active_runtime = this;
    // The default font where the system offers none, such as in a browser.
    [[maybe_unused]] const auto add_font = [](unsigned char* data,
                                              unsigned size) {
        font_database::add_shared_memory(reinterpret_cast<std::byte*>(data),
                                         size);
    };
#ifdef CIRCLE_BUNDLED_UPRIGHT_FONTS
    add_font(Roboto_Regular_ttf, Roboto_Regular_ttf_len);
    add_font(Roboto_Bold_ttf, Roboto_Bold_ttf_len);
#endif
#ifdef CIRCLE_BUNDLED_ITALIC_FONTS
    add_font(Roboto_Italic_ttf, Roboto_Italic_ttf_len);
    add_font(Roboto_BoldItalic_ttf, Roboto_BoldItalic_ttf_len);
#endif
    install_animation_driver(std::make_unique<manual_animation_driver>());
}

runtime::~runtime()
{
    require_owner_thread();
    impl_->completions->close();
    impl_->animation_running_connection.disconnect();
    impl_->animation_driver.reset();
    impl_->timers.clear();
    for (auto& entry : impl_->shortcuts)
    {
        if (entry)
        {
            entry->owner_ = nullptr;
            entry->runtime_ = nullptr;
        }
    }
    impl_->shortcuts.clear();
    live_runtimes.erase(
        std::remove(live_runtimes.begin(), live_runtimes.end(), this),
        live_runtimes.end());
    if (active_runtime == this)
        active_runtime = live_runtimes.empty() ? nullptr : live_runtimes.front();
}

image_cache& runtime::images()
{
    require_owner_thread();
    return impl_->images;
}

runtime* runtime::current()
{
    return active_runtime;
}

runtime* runtime::set_current_for_test(runtime* value)
{
    return std::exchange(active_runtime, value);
}

runtime& runtime::current_required()
{
    if (!active_runtime)
    {
        throw std::logic_error(
            "circle::runtime: create a runtime before Circle objects");
    }
    return *active_runtime;
}

font_database& runtime::fonts()
{
    require_owner_thread();
    return impl_->fonts;
}

const font_database& runtime::fonts() const
{
    require_owner_thread();
    return impl_->fonts;
}

void runtime::install_animation_driver(
    std::unique_ptr<circle::animation_driver> driver)
{
    require_owner_thread();
    if (!driver)
    {
        throw std::invalid_argument(
            "circle::runtime: animation driver cannot be null");
    }

    const bool was_continuous = continuous_frames_requested();
    impl_->animation_running_connection.disconnect();
    impl_->animation_continuous = false;
    impl_->animation_driver = std::move(driver);
    impl_->animation_running_connection =
        impl_->animation_driver->running_changed.connect([this](bool running) {
            const bool previous = continuous_frames_requested();
            impl_->animation_continuous = running;
            const bool current_value = continuous_frames_requested();
            if (previous != current_value)
            {
                continuous_render_changed(current_value);
            }
            if (running)
            {
                notify_wake();
            }
        });
    impl_->animation_continuous = impl_->animation_driver->running();
    const bool is_continuous = continuous_frames_requested();
    if (was_continuous != is_continuous)
    {
        continuous_render_changed(is_continuous);
    }
}

circle::animation_driver& runtime::animation_driver()
{
    require_owner_thread();
    return *impl_->animation_driver;
}

runtime_step_result runtime::advance(std::chrono::nanoseconds delta)
{
    require_owner_thread();
    runtime_activation activation{*this};
    impl_->clock_remainder += std::max(delta, std::chrono::nanoseconds{});
    const auto whole = std::chrono::duration_cast<std::chrono::milliseconds>(
        impl_->clock_remainder);
    impl_->clock_remainder -= whole;
    const auto bounded_delta = static_cast<std::uint64_t>(whole.count());
    if (bounded_delta >
        std::numeric_limits<std::uint64_t>::max() - impl_->clock_ms)
    {
        impl_->clock_ms = std::numeric_limits<std::uint64_t>::max();
    }
    else
    {
        impl_->clock_ms += bounded_delta;
    }

    for (auto& task : impl_->completions->take())
    {
        if (task->posted)
        {
            task->completion();
            continue;
        }
        detail::run_deferred_work(*task);
        task->finished.store(true, std::memory_order_release);
        --impl_->pending_tasks;
        if (task->cancelled.load(std::memory_order_acquire))
        {
            continue;
        }
        if (task->error)
        {
            try
            {
                std::rethrow_exception(task->error);
            }
            catch (const std::exception& failure)
            {
                report_diagnostic(
                    {diagnostic_category::resources,
                     std::string{"Background task failed: "} + failure.what()});
            }
            catch (...)
            {
                report_diagnostic({diagnostic_category::resources,
                                   "Background task failed."});
            }
            continue;
        }
        if (task->completion)
        {
            task->completion();
        }
    }

    for (;;)
    {
        auto next = std::min_element(
            impl_->timers.begin(), impl_->timers.end(),
            [](const auto& first, const auto& second) {
                return first.deadline < second.deadline;
            });
        if (next == impl_->timers.end() || next->deadline > impl_->clock_ms)
        {
            break;
        }

        const auto record = *next;
        impl_->timers.erase(next);
        if (record.repeat && record.owner && record.owner->id_ == record.id)
        {
            auto repeated = record;
            const auto interval = std::max(1u, record.interval);
            const auto limit = std::numeric_limits<std::uint64_t>::max();
            // Like QTimerInfoList, the next timeout follows the previous one,
            // so late frames do not accumulate drift; a timer that fell more
            // than an interval behind restarts from now.
            const auto after_previous = record.deadline > limit - interval
                                            ? limit
                                            : record.deadline + interval;
            repeated.deadline = after_previous >= impl_->clock_ms
                                    ? after_previous
                                    : (impl_->clock_ms > limit - interval
                                           ? limit
                                           : impl_->clock_ms + interval);
            impl_->timers.push_back(repeated);
        }
        if (record.owner && record.owner->id_ == record.id)
        {
            record.owner->fire(record.id);
        }
    }

    if (auto* manual = dynamic_cast<manual_animation_driver*>(
            impl_->animation_driver.get()))
    {
        manual->tick(whole);
    }
    return state();
}

runtime_step_result runtime::state() const
{
    require_owner_thread();
    runtime_step_result result;
    result.continuous_frames = continuous_frames_requested();
    if (!impl_->completions->empty() ||
        (!detail::background_threads_available() && impl_->pending_tasks))
    {
        result.next_timer = std::chrono::milliseconds{0};
        return result;
    }
    if (!impl_->timers.empty())
    {
        const auto next = std::min_element(
            impl_->timers.begin(), impl_->timers.end(),
            [](const auto& first, const auto& second) {
                return first.deadline < second.deadline;
            });
        const auto remaining = next->deadline > impl_->clock_ms
                                   ? next->deadline - impl_->clock_ms
                                   : std::uint64_t{};
        result.next_timer = std::chrono::milliseconds{
            static_cast<std::chrono::milliseconds::rep>(
                std::min<std::uint64_t>(
                    remaining,
                    static_cast<std::uint64_t>(
                        std::numeric_limits<std::int64_t>::max())))};
    }
    return result;
}

task_handle runtime::run_in_background(
    std::function<void(const task_cancellation&)> work,
    std::function<void()> completion)
{
    require_owner_thread();
    auto task = std::make_shared<detail::background_task_state>();
    task->work = std::move(work);
    task->completion = std::move(completion);
    ++impl_->pending_tasks;
    detail::submit_background_task(task, impl_->completions);
    if (!detail::background_threads_available())
    {
        notify_wake();
    }
    return task_handle{std::move(task)};
}

void runtime::post(std::function<void()> task)
{
    poster()(std::move(task));
}

std::function<void(std::function<void()>)> runtime::poster() const
{
    return [queue = impl_->completions](std::function<void()> task) {
        auto state = std::make_shared<detail::background_task_state>();
        state->completion = std::move(task);
        state->posted = true;
        queue->push(std::move(state));
    };
}

std::size_t runtime::pending_background_tasks() const
{
    require_owner_thread();
    return impl_->pending_tasks;
}

void runtime::set_background_wake(std::function<void()> wake)
{
    require_owner_thread();
    impl_->completions->set_wake(std::move(wake));
}

void task_handle::cancel()
{
    if (state_)
    {
        state_->cancelled.store(true, std::memory_order_release);
    }
}

bool task_handle::pending() const
{
    return state_ && !state_->finished.load(std::memory_order_acquire) &&
           !state_->cancelled.load(std::memory_order_acquire);
}

continuous_render_token runtime::request_continuous_frames()
{
    require_owner_thread();
    const bool previous = continuous_frames_requested();
    ++impl_->continuous_tokens;
    if (!previous)
    {
        continuous_render_changed(true);
    }
    notify_wake();
    return continuous_render_token{*this};
}

void runtime::release_continuous_frames()
{
    require_owner_thread();
    if (!impl_->continuous_tokens)
    {
        return;
    }
    const bool previous = continuous_frames_requested();
    --impl_->continuous_tokens;
    const bool current_value = continuous_frames_requested();
    if (previous != current_value)
    {
        continuous_render_changed(current_value);
    }
}

bool runtime::continuous_frames_requested() const
{
    return impl_->continuous_tokens != 0 || impl_->animation_continuous;
}

std::uint64_t runtime::start_timer(timer& owner, unsigned interval, bool repeat)
{
    require_owner_thread();
    stop_timer(owner);
    auto id = impl_->next_timer_id++;
    if (!id)
    {
        id = impl_->next_timer_id++;
    }
    const auto duration = std::max(1u, interval);
    const auto deadline =
        impl_->clock_ms > std::numeric_limits<std::uint64_t>::max() - duration
            ? std::numeric_limits<std::uint64_t>::max()
            : impl_->clock_ms + duration;
    impl_->timers.push_back({&owner, id, deadline, interval, repeat});
    notify_wake();
    return id;
}

void runtime::stop_timer(timer& owner)
{
    require_owner_thread();
    impl_->timers.erase(
        std::remove_if(impl_->timers.begin(), impl_->timers.end(),
                       [&](const auto& record) {
                           return record.owner == &owner;
                       }),
        impl_->timers.end());
}

void runtime::register_shortcut(tracking_ptr<shortcut> value)
{
    require_owner_thread();
    impl_->shortcuts.erase(
        std::remove_if(impl_->shortcuts.begin(), impl_->shortcuts.end(),
                       [](const auto& entry) { return !entry; }),
        impl_->shortcuts.end());
    impl_->shortcuts.push_back(std::move(value));
}

void runtime::unregister_shortcut(shortcut* value)
{
    require_owner_thread();
    for (auto& entry : impl_->shortcuts)
    {
        if (entry.get() == value)
        {
            entry = {};
        }
    }
}

bool runtime::dispatch_shortcut(scene& owner, key_event& event)
{
    require_owner_thread();
    std::vector<tracking_ptr<shortcut>> matches;
    for (auto& candidate : impl_->shortcuts)
    {
        if (candidate && candidate->matches(owner, event))
        {
            matches.push_back(candidate);
        }
    }
    if (matches.empty())
    {
        return false;
    }

    event.accepted = true;
    // Like QShortcutMap, newer shortcuts come first and repeated presses of
    // an ambiguous sequence notify one candidate at a time in turn.
    std::reverse(matches.begin(), matches.end());
    std::vector<const shortcut*> match_identities;
    for (const auto& candidate : matches)
    {
        match_identities.push_back(candidate.get());
    }
    if (match_identities != impl_->previous_shortcut_matches)
    {
        impl_->previous_shortcut_matches = std::move(match_identities);
        impl_->ambiguous_shortcut_turn = 0;
    }
    auto chosen = matches[impl_->ambiguous_shortcut_turn++ % matches.size()];
    if (matches.size() == 1)
    {
        chosen->activated();
    }
    else
    {
        chosen->activated_ambiguously();
    }
    return true;
}

void runtime::detach_shortcuts(scene& owner)
{
    require_owner_thread();
    for (auto& candidate : impl_->shortcuts)
    {
        if (candidate && candidate->owner_ == &owner)
        {
            candidate->owner_ = nullptr;
        }
    }
}

void runtime::notify_wake()
{
    require_owner_thread();
    wake_requested();
}

std::weak_ptr<const void> runtime::lifetime() const
{
    return impl_->lifetime;
}

void runtime::require_owner_thread() const
{
    if (impl_->owner_thread != std::this_thread::get_id())
    {
        throw std::logic_error(
            "circle::runtime: operation called from a non-owner thread");
    }
}

} // namespace circle
