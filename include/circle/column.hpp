#pragma once

#include <circle/positioner.hpp>

namespace circle {

// Places children top to bottom. Invisible children take no space.
class column : public positioner
{
protected:
    void reposition() override;
};

} // namespace circle