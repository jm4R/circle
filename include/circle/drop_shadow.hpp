#pragma once

#include <circle/export.hpp>

#include <circle/color.hpp>
#include <circle/item.hpp>

namespace circle {
struct drop_shadow_impl;

class CIRCLE_API drop_shadow : public item
{
public:
    property<item_ptr> source;
    property<circle::color> color{black};
    property<int> samples{9};
    property<int> radius{4};
    property<unit> spread{0};
    property<unit> horizontal_offset{0};
    property<unit> vertical_offset{0};
    property<bool> transparent_border{true};
    property<bool> cached{false};

    drop_shadow();
    ~drop_shadow() override;

protected:
    void draw(gfx::context ctx) override;
    void invalidate() override;

private:
    std::unique_ptr<drop_shadow_impl> impl_;
};
} // namespace circle
