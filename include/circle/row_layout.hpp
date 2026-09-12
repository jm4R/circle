#pragma once

#include <circle/linear_layout.hpp>

namespace circle {

class row_layout : public linear_layout
{
public:
    row_layout() : linear_layout{axis::horizontal} {}
};

} // namespace circle
