#pragma once

#include <circle/export.hpp>

#include <circle/controls/button.hpp>
#include <circle/controls/text_field.hpp>

namespace circle {

class CIRCLE_API password_field : public text_field
{
public: /*properties*/
    property<bool> password_visible{false};
    property<bool> reveal_button_visible{true};
    property<std::string> reveal_text{"Show"};
    property<std::string> conceal_text{"Hide"};

public:
    password_field();

    tracking_ptr<button> reveal_button() const { return reveal_button_; }

protected:
    void on_theme_changed() override;

private:
    void update_echo_mode();
    void layout_reveal_button();

    tracking_ptr<button> reveal_button_;
};

} // namespace circle
