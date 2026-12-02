#pragma once

#include <circle/read_only_property.hpp>

#include <circle/export.hpp>

#include <circle/controls/control.hpp>

#include <memory>

namespace circle {

class timer;

class CIRCLE_API progress_bar : public control
{
private:
    property<unit> position_{0};
    property<unit> visual_position_{0};

public: /*properties*/
    property<unit> from{0};
    property<unit> to{1};
    property<unit> value{0};
    property<bool> indeterminate{false};

    const read_only_property<unit> position{position_};
    const read_only_property<unit> visual_position{visual_position_};

public:
    progress_bar();
    ~progress_bar() override;

    void describe_accessibility(
        accessible_description& description) const override;
    bool is_mouse_target() const override { return false; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void clamp_value();
    void update_position();
    void update_indeterminate_animation();

    std::unique_ptr<timer> animation_timer_;
    unit animation_phase_{};
    bool clamping_{};
};

} // namespace circle
