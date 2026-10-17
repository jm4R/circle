#pragma once

#include <circle/export.hpp>

#include <circle/positioner.hpp>

namespace circle {

// Places children in a grid. Invisible and zero-sized children take no space.
class CIRCLE_API grid : public positioner
{
public:
    enum flow_t
    {
        left_to_right,
        top_to_bottom
    };

public: /*properties*/
    property<int> rows{-1};
    property<int> columns{-1};
    property<unit> row_spacing;
    property<unit> column_spacing;
    property<flow_t> flow{left_to_right};

public:
    grid();

protected:
    void reposition() override;
};

} // namespace circle