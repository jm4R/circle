#pragma once

#include <circle/export.hpp>

#include <circle/positioner.hpp>

namespace circle {

// Places children left to right. Invisible children take no space.
class CIRCLE_API row : public positioner
{
protected:
    void reposition() override;
};

} // namespace circle