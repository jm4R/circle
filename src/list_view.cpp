#include <circle/list_view.hpp>

#include <circle/reactive/bind.hpp>

namespace circle {

list_view_base::list_view_base()
{
    // Only the scrolling axis gets a content size; the other stays 0, so
    // flickable clamps it to no scrolling at all. flickable also clamps the
    // scroll position whenever these change, so resizing the model or
    // flipping the orientation keeps it in bounds for free.
    content_height = BIND((count, c), (cell_size, cs), (orientation, o),
                          o == list_view_base::vertical ? c * cs : unit{0});
    content_width = BIND((count, c), (cell_size, cs), (orientation, o),
                         o == list_view_base::horizontal ? c * cs : unit{0});

    auto on_change = [this] {
        update_visible();
        redraw();
    };
    content_x.value_changed().connect(on_change);
    content_y.value_changed().connect(on_change);
    width.value_changed().connect(on_change);
    height.value_changed().connect(on_change);
    cell_size.value_changed().connect(on_change);

    orientation.value_changed().connect([this] {
        reset_items();
        update_visible();
        redraw();
    });
}

} // namespace circle
