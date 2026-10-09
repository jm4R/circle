#pragma once

#include <circle/geometry.hpp>

namespace circle {
class scene;
}

namespace circle::detail {

void start_web_text_input(scene& target);
void stop_web_text_input();
void set_web_text_input_area(rect area);

} // namespace circle::detail
