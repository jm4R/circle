#pragma once

#include <circle/fwd.hpp>
#include <circle/reactive/ptr.hpp>

namespace circle {

struct anchor
{
    enum horizontal_mode
    {
        left,
        horizontal_center,
        right
    };

    enum vertical_mode
    {
        top,
        vertical_center,
        bottom
    };
};

class anchors;

struct anchor_horizontal_ref
{
    item& obj;
    anchor::horizontal_mode mode;

    anchor_horizontal_ref& operator=(const anchor_horizontal_ref&);
};

} // namespace circle
