#include <circle/font.hpp>

namespace circle {

font::font()
{
    auto changed = [this] { value_changed(*this); };
    family.value_changed().connect(changed);
    italic.value_changed().connect(changed);
    underline.value_changed().connect(changed);
    strikeout.value_changed().connect(changed);
    bold.value_changed().connect(changed);
    capitalization.value_changed().connect(changed);
    weight.value_changed().connect(changed);
    point_size.value_changed().connect([this, changed] {
        if (*point_size > 0)
        {
            pixel_size = -1;
        }
        changed();
    });
    pixel_size.value_changed().connect([this, changed] {
        if (*pixel_size > 0)
        {
            point_size = -1;
        }
        changed();
    });
}

} // namespace circle
