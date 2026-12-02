#include <circle/icon.hpp>

namespace circle {

icon::icon()
{
    auto changed = [this] { value_changed(*this); };
    name.value_changed().connect(changed);
    source.value_changed().connect(changed);
    width.value_changed().connect(changed);
    height.value_changed().connect(changed);
    color.value_changed().connect(changed);
    cache.value_changed().connect(changed);
}

} // namespace circle
