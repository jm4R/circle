#pragma once

#include <circle/fwd.hpp>

#include <algorithm>
#include <cstddef>
#include <functional>

namespace circle::detail {

// The range one child covers along an axis.
struct child_span
{
    unit start{}, end{};
    bool visible{};
    bool operator==(const child_span&) const = default;
};

// The outermost value on one side and the number of children reaching it.
template <typename Further>
class outer_edge
{
public:
    unit value() const { return value_; }

    void add(unit candidate)
    {
        if (count_ == 0 || Further{}(candidate, value_))
        {
            value_ = candidate;
            count_ = 1;
        }
        else if (candidate == value_)
        {
            ++count_;
        }
    }

    // Returns false when the next outermost value is unknown.
    [[nodiscard]] bool remove(unit previous)
    {
        if (Further{}(value_, previous))
        {
            return true;
        }
        // Unequal values here involve NaN. The count may also be too low after
        // a rebuild that skipped a dying child, so it must not underflow.
        if (previous != value_ || count_ <= 1)
        {
            return false;
        }
        --count_;
        return true;
    }

private:
    unit value_{};
    std::size_t count_{};
};

// Bounds of all children along one axis, maintained without visiting siblings
// unless an edge loses its last child.
class axis_bounds
{
public:
    unit start() const { return start_.value(); }
    unit length() const { return end_.value() - start_.value(); }
    unit visible_end() const { return std::max(unit{}, visible_end_.value()); }

    void add(const child_span& span)
    {
        start_.add(span.start);
        end_.add(span.end);
        if (span.visible)
        {
            visible_end_.add(span.end);
        }
    }

    // Returns false when the bounds must be rebuilt from the remaining spans.
    [[nodiscard]] bool remove(const child_span& span)
    {
        const bool start_known = start_.remove(span.start);
        const bool end_known = end_.remove(span.end);
        const bool visible_end_known =
            !span.visible || visible_end_.remove(span.end);
        return start_known && end_known && visible_end_known;
    }

private:
    outer_edge<std::less<>> start_;
    outer_edge<std::greater<>> end_;
    outer_edge<std::greater<>> visible_end_;
};

} // namespace circle::detail
