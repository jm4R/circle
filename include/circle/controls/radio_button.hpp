#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class CIRCLE_API radio_button : public abstract_button
{
public:
    radio_button();
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;
    bool next_check_state() const override;

    property<unit> indicator_progress_{0};

private:
    void update_motion();
    behavior* indicator_behavior_{};
};

} // namespace circle
