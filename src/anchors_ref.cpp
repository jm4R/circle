#include <circle/anchors_ref.hpp>

#include <circle/anchors.hpp>
#include <circle/item.hpp>

namespace circle {

anchor_horizontal_ref& anchor_horizontal_ref::operator=(
    const anchor_horizontal_ref& other)
{
    obj.anchors.set(mode, other.trackin, other.mode);
    return *this;
}

} // namespace circle
