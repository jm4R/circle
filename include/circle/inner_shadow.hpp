#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>

namespace circle {

struct inner_shadow_impl;

// A colorized, blurred shadow clipped to the source's alpha.
class CIRCLE_API inner_shadow : public item
{
public:
    property<item_ptr> source;
    property<circle::color> color{black};
    property<unit> radius{0};
    property<unit> spread{0.5f};
    property<unit> horizontal_offset{0};
    property<unit> vertical_offset{0};

    inner_shadow();
    ~inner_shadow() override;

protected:
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    std::unique_ptr<inner_shadow_impl> impl_;
};

} // namespace circle
