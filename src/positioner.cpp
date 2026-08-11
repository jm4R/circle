#include <circle/positioner.hpp>

namespace circle {

positioner::positioner()
{
    padding.value_changed().connect([this](unit val) {
        left_padding = val;
        right_padding = val;
        top_padding = val;
        bottom_padding = val;
    });

    auto schedule = [this] { set_polish_needed(); };
    children_changed.connect(schedule);
    child_visibility_changed.connect(schedule);

    // child_geometry_changed is deliberately not subscribed to: row/column
    // chain children with anchors, so sizes propagate on their own. A
    // wrapping positioner (Grid/Flow) would need it.
}

} // namespace circle
