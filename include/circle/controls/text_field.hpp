#pragma once

#include <circle/export.hpp>

#include <circle/controls/detail/text_control.hpp>

namespace circle {

// Themed single-line text control. Like QML TextField, it is a text_input
// and exposes the complete TextInput surface directly.
class CIRCLE_API text_field : public detail::text_control<text_input>
{
public:
    text_field();

protected:
    explicit text_field(unit implicit_background_width);
};

} // namespace circle
