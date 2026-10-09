#pragma once

#include <circle/event.hpp>
#include <circle/geometry.hpp>

#include <string>

namespace circle {
class scene;
}

namespace circle::detail {

void start_web_text_input(scene& target, input_method_hints hints);
void stop_web_text_input();
void set_web_text_input_area(rect area);
void write_web_clipboard(const std::string& text);

} // namespace circle::detail
