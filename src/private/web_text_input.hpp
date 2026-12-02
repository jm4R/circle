#pragma once

#include <circle/event.hpp>
#include <circle/geometry.hpp>

#include <functional>
#include <optional>
#include <string>

namespace circle {
class scene;
}

namespace circle::detail {

void start_web_text_input(scene& target, input_method_hints hints);
void stop_web_text_input();
void set_web_text_input_area(rect area);
void write_web_clipboard(const std::string& text);
void read_web_clipboard(
    std::function<void(std::optional<std::string>)> receive);
bool web_clipboard_readable();

} // namespace circle::detail
