#pragma once

#include <circle/export.hpp>

#include <circle/animation.hpp>

#include <memory>
#include <utility>
#include <vector>

namespace circle {

class CIRCLE_API animation_group : public animation
{
public:
    ~animation_group() override;
    void start() override;
    void stop() override;
    void append(ptr<animation> child);
    void clear();
    std::vector<tracking_ptr<animation>> animations() const;

    template <typename T, typename... Args>
    tracking_ptr<T> add(Args&&... args)
    {
        auto child = make_ptr<T>(std::forward<Args>(args)...);
        auto result = tracking_from(child.get());
        append(ptr<animation>{std::move(child)});
        return result;
    }

protected:
    explicit animation_group(bool parallel);
    animation_group(circle::runtime& owner, bool parallel);

private:
    struct state;
    std::shared_ptr<state> state_;
    void begin();
    std::int64_t total_time() const override;
    std::int64_t remaining_time() const override;
    void advance_managed(int delta_ms) override;
    static bool current(const std::shared_ptr<state>& s,
                        std::uint64_t generation);
    static void cancel(const std::shared_ptr<state>& s);
    static void finish(const std::shared_ptr<state>& s);
    static bool start_cycle(const std::shared_ptr<state>& s,
                            std::uint64_t generation);
    static bool start_next(const std::shared_ptr<state>& s,
                           std::uint64_t generation);
    static void advance(const std::shared_ptr<state>& s, int delta_ms);
};

} // namespace circle
