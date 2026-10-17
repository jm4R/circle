#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <functional>

namespace circle {

class CIRCLE_API component : public object
{
public:
    using factory = std::function<ptr<item>()>;
    explicit component(factory create) : create_{std::move(create)} {}
    ptr<item> create() const { return create_ ? create_() : ptr<item>{}; }

private:
    factory create_;
};
} // namespace circle
