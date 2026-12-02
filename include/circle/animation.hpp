#pragma once

#include <circle/export.hpp>

#include <circle/object.hpp>
#include <circle/reactive/signal.hpp>

#include <cstdint>
#include <stdexcept>

namespace circle {

class animation_group;

class CIRCLE_API animation : public object
{
public:
    property<int> loops{1};
    property<bool> running{false};
    signal<> finished;

    virtual void start() = 0;
    virtual void stop() = 0;

protected:
    bool managed_{};
    bool completed_{};
    void require_start_permission()
    {
        if (managed_ && !controlled_)
        {
            running = false;
            throw std::logic_error(
                "a grouped animation is started by its group");
        }
    }

private:
    bool controlled_{};
    tracking_ptr<animation> group_;
    void start_managed()
    {
        auto self = tracking_from(this);
        controlled_ = true;
        try
        {
            start();
        }
        catch (...)
        {
            if (self)
            {
                self->controlled_ = false;
            }
            throw;
        }
        if (self)
        {
            self->controlled_ = false;
        }
    }
    virtual std::int64_t total_time() const = 0;
    virtual std::int64_t remaining_time() const = 0;
    virtual void advance_managed(int delta_ms) = 0;
    friend class animation_group;
};

} // namespace circle
