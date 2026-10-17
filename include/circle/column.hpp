#pragma once

#include <circle/export.hpp>

#include <circle/positioner.hpp>

namespace circle {

// Places children top to bottom. Invisible children take no space.
class CIRCLE_API column : public positioner
{
protected:
    void reposition() override;
};

} // namespace circle