#pragma once

#include <circle/controls/abstract_button.hpp>

namespace circle {

class button : public abstract_button
{
public: /*properties*/
    property<bool> flat{false};
    property<bool> highlighted{false};

public:
    button();

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
};

} // namespace circle
