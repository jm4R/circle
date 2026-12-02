#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>

namespace circle {
struct opacity_mask_impl;

class CIRCLE_API opacity_mask : public item
{
public:
    property<item_ptr> source;
    property<item_ptr> mask_source;
    property<bool> invert{false};
    property<bool> cached{false};

    opacity_mask();
    ~opacity_mask() override;

protected:
    void draw(gfx::context ctx) override;

private:
    std::unique_ptr<opacity_mask_impl> impl_;
};
} // namespace circle
