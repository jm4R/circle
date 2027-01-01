#pragma once

#include <circle/accessibility.hpp>

namespace circle::detail {

rect scene_bounds(const item& value);

// Node for the delegate of a view. It takes the description of a delegate that
// is no more than its role, and keeps any other one inside of it.
accessible_node describe_delegate(const item& delegate, accessible_role role);

} // namespace circle::detail
