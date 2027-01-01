#pragma once

#include <circle/export.hpp>

#include <circle/gradient.hpp>
#include <circle/item.hpp>

namespace circle {
struct conical_gradient_impl;

class CIRCLE_API conical_gradient : public item
{
public:
    property<item_ptr> source;
    property<circle::gradient> gradient{circle::gradient{
        circle::orientation::vertical,
        {gradient_stop{0.f, white}, gradient_stop{1.f, black}}}};
    property<unit> horizontal_offset{0};
    property<unit> vertical_offset{0};
    property<float> angle{0};
    property<bool> cached{false};

    conical_gradient();
    ~conical_gradient() override;

protected:
    void draw(gfx::context ctx) override;

private:
    std::unique_ptr<conical_gradient_impl> impl_;
};
} // namespace circle
