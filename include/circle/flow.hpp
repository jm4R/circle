#pragma once

#include <circle/export.hpp>

#include <circle/positioner.hpp>

namespace circle {

// Places children sequentially and wraps them at an explicit width or height.
// Invisible and zero-sized children take no space.
class CIRCLE_API flow_item : public positioner
{
public:
    enum flow_t
    {
        left_to_right,
        top_to_bottom
    };

public: /*properties*/
    property<flow_t> flow{left_to_right};

public:
    flow_item();
    ~flow_item() override;

protected:
    void reposition() override;

private:
    bool width_constrained_{false};
    bool height_constrained_{false};
};

using flow = flow_item;

} // namespace circle
