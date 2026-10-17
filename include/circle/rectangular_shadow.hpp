#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>

namespace circle {

class CIRCLE_API rectangular_shadow : public item
{
public: /*properties*/
    property<circle::color> color{circle::color{0, 0, 0, 255}};
    property<unit> blur{0};
    property<unit> spread{0};
    property<unit> radius{0};
    property<unit> offset_x{0};
    property<unit> offset_y{0};
    property<bool> cached{false};
    property<bool> antialiasing{true};

public:
    explicit rectangular_shadow();

protected:
    void draw(gfx::context ctx) override;
};

} // namespace circle
