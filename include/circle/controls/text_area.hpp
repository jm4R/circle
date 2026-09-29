#pragma once

#include <circle/controls/detail/text_control.hpp>

namespace circle {

// Themed multi-line text control. Like QML TextArea, it is a text_edit and
// exposes the complete TextEdit surface directly. To scroll it, place it in
// a scroll_area; QML's attached TextArea.flickable is not available.
class text_area : public detail::text_control<text_edit>
{
public:
    text_area();
};

} // namespace circle
