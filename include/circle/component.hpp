#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <functional>
#include <memory>

namespace circle {

class CIRCLE_API component : public object
{
public:
    using factory = std::function<ptr<item>()>;
    explicit component(factory create)
        : create_{std::make_shared<factory>(std::move(create))}
    {
    }
    ptr<item> create() const
    {
        // Creation may destroy the component that owns the active callable.
        auto create = create_;
        return *create ? (*create)() : ptr<item>{};
    }

private:
    std::shared_ptr<factory> create_;
};
} // namespace circle
