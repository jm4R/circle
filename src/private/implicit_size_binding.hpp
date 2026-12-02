#pragma once

#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>

// Keeping the default provider identifiable also detects same-value
// assignments.
namespace circle::detail {
class implicit_size_binding : public value_provider<unit>
{
public:
    implicit_size_binding(value_provider_ptr<unit> source,
                          std::function<void()> detached)
        : source_{std::move(source)}, detached_{std::move(detached)}
    {
    }
    ~implicit_size_binding() override { detached_(); }
    void set_updating_callback(std::function<void()> callback) override
    {
        source_->set_updating_callback(std::move(callback));
    }
    void set_updated_callback(std::function<void()> callback) override
    {
        source_->set_updated_callback(std::move(callback));
    }
    void set_before_invalid_callback(std::function<void()> callback) override
    {
        source_->set_before_invalid_callback(std::move(callback));
    }
    unit get() override { return source_->get(); }

private:
    value_provider_ptr<unit> source_;
    std::function<void()> detached_;
};
} // namespace circle::detail
