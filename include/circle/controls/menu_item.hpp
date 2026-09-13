#pragma once

#include <circle/controls/abstract_button.hpp>

namespace circle {

class menu_item : public abstract_button
{
public: /*properties*/
    property<std::string> shortcut;

public: /*signals*/
    signal<> triggered;

public:
    menu_item();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
