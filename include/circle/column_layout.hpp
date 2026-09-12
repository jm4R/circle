#pragma once

#include <circle/linear_layout.hpp>

namespace circle {

class column_layout : public linear_layout
{
public:
    column_layout() : linear_layout{axis::vertical} {}
};

} // namespace circle
