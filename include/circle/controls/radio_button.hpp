#pragma once

#include <circle/controls/abstract_button.hpp>

#include <string>

namespace circle {

class radio_button : public abstract_button
{
public: /*properties*/
    property<std::string> group;

public:
    radio_button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    bool next_check_state() const override;

private:
    void enforce_exclusive();
    bool updating_group_{};
};

} // namespace circle
