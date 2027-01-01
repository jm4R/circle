#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/spin_box_control.hpp>

namespace circle {

class CIRCLE_API double_spin_box : public detail::spin_box_control
{
public: /*properties*/
    property<double> from{0.0};
    property<double> to{99.99};
    property<double> value{0.0};
    property<double> step_size{1.0};
    property<int> decimals{2};

public:
    double_spin_box();
    void describe_accessibility(
        accessible_description& description) const override;

private:
    void step(bool increase, bool user_initiated) override;
    void commit_editor() override;
    void refresh_children() override;
    void set_value(double candidate, bool user_initiated);
    double constrained(double candidate) const;
    void normalize_value();
    void update_text();

    double last_value_{};
    bool updating_{};
};

} // namespace circle
