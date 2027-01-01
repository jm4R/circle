#pragma once

#include <circle/behavior.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <optional>
#include <utility>

namespace circle::detail {

// Applies theme values to a styleable property until the property is assigned
// from outside, like a Qt Quick font or palette attribute that stops
// inheriting once set. An assigned value stays even when a later theme value
// equals it.
template <typename T>
class theme_follower
{
public:
    explicit theme_follower(property<T>& target)
        : target_{target}, assignment_{target.value_changed().connect([this] {
              // A Behavior delivers a theme value later, sample by sample.
              if (!applying_ &&
                  !(applied_ && behavior<T>::target_of(target_) == applied_))
              {
                  assigned_ = true;
              }
          })}
    {
    }

    theme_follower(const theme_follower&) = delete;
    theme_follower& operator=(const theme_follower&) = delete;

    void apply(T next)
    {
        if (assigned_)
        {
            return;
        }
        applied_ = next;
        applying_ = true;
        target_ = std::move(next);
        applying_ = false;
    }

private:
    property<T>& target_;
    std::optional<T> applied_;
    scoped_connection assignment_;
    bool assigned_{};
    bool applying_{};
};

} // namespace circle::detail
