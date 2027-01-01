#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/spin_box_control.hpp>
#include <circle/validator.hpp>

namespace circle {

class CIRCLE_API spin_box : public detail::spin_box_control
{
public: /*properties*/
    property<int> from{0};
    property<int> to{99};
    property<int> value{0};
    property<int> step_size{1};

public:
    spin_box();
    void describe_accessibility(
        accessible_description& description) const override;

private:
    void step(bool increase, bool user_initiated) override;
    void commit_editor() override;
    void refresh_children() override;
    void set_value(long long candidate, bool user_initiated, bool allow_wrap);
    void normalize_value();
    void update_text();

    bool updating_{};
    // The Basic style's IntValidator bounded by from and to.
    ptr<int_validator> editor_validator_;
};

} // namespace circle
