#pragma once

#include <circle/cursor.hpp>
#include <circle/event.hpp>
#include <circle/geometry.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace circle {

struct file_dialog_request;
struct platform_drag_request;
enum class drop_action : std::uint32_t;

// What a scene asks of the platform or framework it is shown in. Every
// function is optional and called on the owner thread of the scene. Providing
// show_file_dialog needs circle/file_dialog.hpp, and start_drag
// circle/drag.hpp.
struct platform_services
{
    std::function<void(cursor_shape)> set_cursor{};

    // An editor gained or lost focus. Starting again updates the hints.
    std::function<void(input_method_hints)> start_text_input{};
    std::function<void()> stop_text_input{};
    // Scene coordinates of the caret, for the candidates of an input method.
    std::function<void(rect)> set_text_input_area{};
    // Surrounding text, caret, anchor and hints whenever they change.
    std::function<void(const input_method_state&)> set_input_method_state{};

    std::function<std::string()> read_clipboard{};
    std::function<void(std::string_view)> write_clipboard{};
    // For a clipboard that answers later: call the argument once, on the owner
    // thread. The Paste command of editors prefers it to read_clipboard.
    std::function<void(std::function<void(std::string)>)> request_clipboard{};

    // Shows a dialog and later calls request.finish.
    std::function<void(file_dialog_request)> show_file_dialog{};
    // Runs an operating-system drag for drag_type automatic; nothing lets
    // Circle drag internally.
    std::function<std::optional<drop_action>(const platform_drag_request&)>
        start_drag{};
};

} // namespace circle
