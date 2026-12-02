#pragma once

#include <circle/reactive/signal.hpp>

#include <algorithm>
#include <vector>

namespace circle::detail {
template <typename... Args>
class connected_signal : public signal<Args...>
{
public:
    template <typename F, typename... Bound>
    connection connect(F&& slot, Bound&&... bound) const
    {
        prune();
        auto value = signal<Args...>::connect(std::forward<F>(slot),
                                              std::forward<Bound>(bound)...);
        connections_.push_back(value);
        return value;
    }

    template <typename F>
    connection operator+=(F&& slot) const
    {
        return connect(std::forward<F>(slot));
    }

    bool connected() const
    {
        prune();
        return !connections_.empty();
    }

private:
    void prune() const
    {
        connections_.erase(
            std::remove_if(connections_.begin(), connections_.end(),
                           [](const auto& value) { return !value.active(); }),
            connections_.end());
    }
    mutable std::vector<connection> connections_;
};
} // namespace circle::detail
