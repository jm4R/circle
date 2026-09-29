#include <circle/controls/text_field.hpp>

namespace circle {

text_field::text_field() : text_field(180) {}

text_field::text_field(unit implicit_background_width)
    : text_control(implicit_background_width, false)
{
    vertical_alignment = align_vcenter;
}

} // namespace circle
