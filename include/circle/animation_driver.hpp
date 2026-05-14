#pragma once

#include <circle/reactive/ptr.hpp>

#include <memory>
#include <vector>

namespace circle {

class application;
class number_animation;

class animation_driver
{
public:
    virtual ~animation_driver();

    static animation_driver& instance();

    bool running() const { return !animations_.empty(); }

protected:
    virtual void started() = 0;
    virtual void stopped() = 0;
    void advance(int delta_ms);

private:
    friend class number_animation;
    void add(tracking_ptr<number_animation> anim);
    void remove(number_animation* anim);

    std::vector<tracking_ptr<number_animation>> animations_;
};

std::unique_ptr<animation_driver> make_timer_driver();
std::unique_ptr<animation_driver> make_vsync_driver();

} // namespace circle
