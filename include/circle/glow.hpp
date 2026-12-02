#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>

namespace circle {

struct glow_impl;

// A colorized, blurred copy of source alpha composited behind the source.
class CIRCLE_API glow : public item
{
public:
    property<item_ptr> source;
    property<circle::color> color{white};
    property<unit> radius{4};
    property<unit> spread{0.5f};
    property<bool> transparent_border{true};
    property<bool> cached{false};

    glow();
    ~glow() override;

protected:
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    std::unique_ptr<glow_impl> impl_;
};

} // namespace circle
