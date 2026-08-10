#pragma once

#include <circle/item.hpp>

namespace circle {
class column : public item
{
public: /*properties*/
    property<unit> spacing;
    property<unit> top_padding;
    property<unit> left_padding;
    property<unit> right_padding;
    property<unit> bottom_padding;
    property<unit> padding;

public:
    explicit column();

protected:
    void reposition() override;
};

} // namespace circle