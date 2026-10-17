#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/spin_box_control.hpp>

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

private:
    void step(bool increase) override;
    void commit_editor() override;
    void refresh_children() override;
    void set_user_value(long long candidate);
    void normalize_value();
    void update_text();

    bool updating_{};
};

} // namespace circle
