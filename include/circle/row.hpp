#pragma once

#include <circle/positioner.hpp>

namespace circle {

// Places children left to right. Invisible children take no space.
class row : public positioner
{
protected:
    void reposition() override;
};

} // namespace circle