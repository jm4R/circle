#pragma once

#include <circle/color.hpp>
#include <circle/gradient.hpp>
#include <circle/item.hpp>

namespace circle {
class rectangle : public item
{
public: /*properties*/
    property<circle::color> color;
    property<unit> radius;
    property<bool> antialiasing{true};
    property<circle::gradient> gradient;
    property<circle::color> border_color;
    property<unit> border_width;

public:
    explicit rectangle();

protected:
    void draw(sdl::context ctx) override;

private:
    struct dims
    {
        unit x, y, w, h, r;
    };

    void draw_impl(sdl::context ctx, dims d);

    void draw_simple(sdl::context& ctx, circle::color c, dims d);
    void draw_gradient_vertical(sdl::context& ctx, dims d);
    void draw_gradient_horizontal(sdl::context& ctx, dims d);
    void draw_gradient_with_radius(sdl::context& ctx, dims d);
    void draw_color_with_radius(sdl::context& ctx, circle::color c, dims d);
    void draw_with_border(sdl::context ctx, dims d);
};

} // namespace circle