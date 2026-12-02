#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/gradient.hpp>
#include <circle/item.hpp>

#include <memory>

namespace circle {

struct rectangle_impl;

class CIRCLE_API rectangle : public item
{
public: /*properties*/
    property<circle::color> color;
    property<unit> radius_top_left;
    property<unit> radius_top_right;
    property<unit> radius_bottom_right;
    property<unit> radius_bottom_left;
    property<unit> radius;
    property<bool> antialiasing{true};
    property<circle::gradient> gradient;
    property<circle::color> border_color;
    property<unit> border_width;

public:
    explicit rectangle();
    ~rectangle();

protected:
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    void draw_inside_color(gfx::context ctx);
    void draw_inside_gradient(gfx::context ctx);
    void draw_border(gfx::context ctx);

    std::unique_ptr<rectangle_impl> impl_;
};

} // namespace circle