#pragma once

#include <circle/export.hpp>

#include <circle/controls/abstract_button.hpp>

#include <string>

namespace circle {

class CIRCLE_API radio_button : public abstract_button
{
public: /*properties*/
    property<std::string> group;

public:
    radio_button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;
    bool next_check_state() const override;

    property<unit> indicator_progress_{0};

private:
    void enforce_exclusive();
    void update_motion();
    behavior* indicator_behavior_{};
    bool updating_group_{};
};

} // namespace circle
