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

    auto schedule = [this] {
        // The moves we perform in reposition() are not a reason to reposition
        // again; without this every layout pass would arm a redundant one.
        if (!repositioning_)
        {
            set_polish_needed();
        }
    };
    children_changed.connect(schedule);
    child_visibility_changed.connect(schedule);
    child_geometry_changed.connect(schedule);
}

void positioner::polish()
{
    repositioning_ = true;
    reposition();
    repositioning_ = false;

    // Outside the guard on purpose: growing changes our own size, and children
    // anchored to us legitimately need another pass because of it.
    implicit_width = children_width;
    implicit_height = children_height;
}

} // namespace circle
