#pragma once

#include <circle/geometry.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace circle::detail {

// Estimates pointer velocity in units per second from the samples of the
// last 100 ms, so a pause before release yields a slow flick.
class velocity_tracker
{
public:
    void reset(point position, std::uint64_t nanoseconds)
    {
        count_ = 0;
        add(position, nanoseconds);
    }

    void add(point position, std::uint64_t nanoseconds)
    {
        samples_[(first_ + count_) % samples_.size()] = {position, nanoseconds};
        if (count_ < samples_.size())
        {
            ++count_;
        }
        else
        {
            first_ = (first_ + 1) % samples_.size();
        }
    }

    point velocity() const
    {
        if (count_ < 2)
        {
            return {};
        }
        const auto& last = samples_[(first_ + count_ - 1) % samples_.size()];
        constexpr std::uint64_t window = 100'000'000;
        std::size_t oldest = count_ - 1;
        while (oldest > 0)
        {
            const auto& candidate =
                samples_[(first_ + oldest - 1) % samples_.size()];
            if (last.time - candidate.time > window)
            {
                break;
            }
            --oldest;
        }
        const auto& first = samples_[(first_ + oldest) % samples_.size()];
        if (last.time <= first.time)
        {
            return {};
        }
        const float seconds =
            static_cast<float>(last.time - first.time) / 1'000'000'000.0f;
        return {(last.position.x - first.position.x) / seconds,
                (last.position.y - first.position.y) / seconds};
    }

private:
    struct sample
    {
        point position;
        std::uint64_t time{};
    };

    std::array<sample, 16> samples_{};
    std::size_t first_{};
    std::size_t count_{};
};

} // namespace circle::detail
