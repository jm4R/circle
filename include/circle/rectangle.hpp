#pragma once

#include <circle/color.hpp>
#include <circle/gradient.hpp>
#include <circle/item.hpp>

#include <memory>

namespace circle {

struct rectangle_impl;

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
    ~rectangle();

protected:
    void draw(sdl::context ctx) override;
    void invalidate() override;

private:
    void draw_inside_color(sdl::context ctx);
    void draw_inside_gradient(sdl::context ctx);
    void draw_border(sdl::context ctx);

    std::unique_ptr<rectangle_impl> impl_;
};

} // namespace circle