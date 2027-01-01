#pragma once

#include <circle/export.hpp>

#include <circle/gradient.hpp>
#include <circle/item.hpp>

#include <memory>

namespace circle {

struct radial_gradient_impl;

// Elliptical gradient filling the item, optionally masked by source alpha.
class CIRCLE_API radial_gradient : public item
{
public:
    property<item_ptr> source;
    property<circle::gradient> gradient{circle::gradient{
        circle::orientation::vertical,
        {gradient_stop{0.f, white}, gradient_stop{1.f, black}}}};
    property<unit> horizontal_offset{0};
    property<unit> vertical_offset{0};
    property<unit> horizontal_radius{0};
    property<unit> vertical_radius{0};
    property<float> angle{0};
    property<bool> cached{false};

    radial_gradient();
    ~radial_gradient() override;

protected:
    void draw(gfx::context ctx) override;

private:
    std::unique_ptr<radial_gradient_impl> impl_;
};

} // namespace circle
