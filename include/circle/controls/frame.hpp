#pragma once

#include <circle/export.hpp>

#include <circle/controls/pane.hpp>

namespace circle {

// A pane with a border instead of a background.
class CIRCLE_API frame : public pane
{
public:
    frame() = default;

    void describe_accessibility(
        accessible_description& description) const override;

protected:
    void draw(gfx::context ctx) override;
};

} // namespace circle
