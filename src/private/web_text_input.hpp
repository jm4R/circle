#pragma once

#include <circle/event.hpp>
#include <circle/geometry.hpp>

namespace circle {
class scene;
}

namespace circle::detail {

void start_web_text_input(scene& target, input_method_hints hints);
void stop_web_text_input();
void set_web_text_input_area(rect area);

} // namespace circle::detail
