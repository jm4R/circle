#pragma once

#include <circle/item.hpp>

#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace circle {

// A copyable runtime item factory, corresponding to the value carried by
// QML Component references.
class component
{
public:
    using factory_t = std::function<ptr<item>()>;

    component() = default;
    explicit component(factory_t factory)
        : factory_{factory ? std::make_shared<factory_t>(std::move(factory))
                           : nullptr}
    {
    }

    ptr<item> create() const
    {
        return factory_ ? (*factory_)() : ptr<item>{};
    }

    explicit operator bool() const noexcept { return !!factory_; }

    friend bool operator==(const component& lhs, const component& rhs) noexcept
    {
        return lhs.factory_ == rhs.factory_;
    }

    friend bool operator!=(const component& lhs, const component& rhs) noexcept
    {
        return !(lhs == rhs);
    }

private:
    std::shared_ptr<factory_t> factory_;
};

template <typename ItemType>
component make_component()
{
    static_assert(std::is_base_of_v<item, ItemType>,
                  "Components can only create items");
    return component{[] { return make_ptr<ItemType>(); }};
}

} // namespace circle
