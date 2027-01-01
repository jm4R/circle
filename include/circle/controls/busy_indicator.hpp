#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

#include <memory>

namespace circle {

class timer;

// Dots running in a circle while something takes an unknown time.
class CIRCLE_API busy_indicator : public control
{
public: /*properties*/
    // Shows nothing, but keeps its place, while false.
    property<bool> running{true};

public:
    busy_indicator();
    ~busy_indicator() override;

    void describe_accessibility(
        accessible_description& description) const override;
    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void update_animation();

    std::unique_ptr<timer> animation_timer_;
    // Turns done, from 0 to 1.
    unit phase_{};
};

} // namespace circle
