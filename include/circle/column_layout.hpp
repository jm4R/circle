#pragma once

#include <circle/export.hpp>

#include <circle/linear_layout.hpp>

namespace circle {

class CIRCLE_API column_layout : public linear_layout
{
public:
    column_layout() : linear_layout{axis::vertical} {}
};

} // namespace circle
