#pragma once

#include <circle/export.hpp>

#include <circle/linear_layout.hpp>

namespace circle {

class CIRCLE_API row_layout : public linear_layout
{
public:
    row_layout() : linear_layout{axis::horizontal} {}
};

} // namespace circle
