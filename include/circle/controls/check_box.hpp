#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

namespace circle {

class CIRCLE_API check_box : public abstract_button
{
public: /*properties*/
    // `checked` is true only for check_state::checked, as in Qt.
    property<circle::check_state> check_state{circle::check_state::unchecked};
    // Lets user interaction cycle through partially_checked.
    property<bool> tristate{false};

public:
    check_box();
    void describe_accessibility(
        accessible_description& description) const override;

protected:
    bool advance_check_state() override;
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

    property<unit> indicator_progress_{0};

private:
    bool synchronizing_{};
    void update_motion();
    behavior<unit>* indicator_behavior_{};
};

} // namespace circle
