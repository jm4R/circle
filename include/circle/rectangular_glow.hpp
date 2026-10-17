#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>

namespace circle {

// Fast source-free glow for rectangular and rounded-rectangular content.
class CIRCLE_API rectangular_glow : public item
{
public:
    property<circle::color> color{white};
    property<unit> glow_radius{0};
    property<unit> spread{0};
    property<unit> corner_radius{0};
    property<bool> cached{false};

    rectangular_glow();

protected:
    void draw(gfx::context ctx) override;
};

} // namespace circle
