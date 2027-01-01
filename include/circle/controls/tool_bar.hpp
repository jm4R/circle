#pragma once

#include <circle/export.hpp>

#include <circle/controls/pane.hpp>

namespace circle {

// A pane without padding for the top or bottom of a window. A single child,
// usually a row_layout, provides the implicit size.
class CIRCLE_API tool_bar : public pane
{
public:
    enum position_t
    {
        header,
        footer
    };

public: /*properties*/
    property<position_t> position{header};

public:
    tool_bar();

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
    unit background_height() const override;
};

} // namespace circle
