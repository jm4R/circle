#pragma once

#include <circle/export.hpp>

#include <circle/drag.hpp>
#include <circle/event.hpp>
#include <circle/file_dialog.hpp>
#include <circle/item.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace circle {

enum class embedded_gl_state_policy
{
    preserve,
    host_resets
};

struct embedded_view_options
{
    embedded_gl_state_policy gl_state{embedded_gl_state_policy::preserve};
    // post_event rejects the newest event when this per-view limit is full.
    std::size_t posted_event_capacity{256};
};

struct embedded_platform_services
{
    std::function<void(cursor_shape)> set_cursor;
    std::function<void(bool)> set_text_input_active;
    std::function<void(rect)> set_input_method_area;
    std::function<std::string()> read_clipboard;
    std::function<void(std::string_view)> write_clipboard;
    // Surrounding text, caret/anchor and hints whenever they change.
    std::function<void(const input_method_state&)> set_input_method_state;
    // Runs a host (operating-system) drag for drag_type automatic; return
    // nothing to let Circle drag internally.
    std::function<std::optional<drop_action>(const platform_drag_request&)>
        start_drag;
    // Shows a file dialog of the host and later calls request.finish.
    std::function<void(file_dialog_request)> show_file_dialog;
};

class CIRCLE_API embedded_view
{
public:
    explicit embedded_view(embedded_view_options options = {});
    ~embedded_view();

    embedded_view(const embedded_view&) = delete;
    embedded_view& operator=(const embedded_view&) = delete;

    void initialize_opengl(void* context_identity);
    void set_size(int logical_width, int logical_height,
                  float device_pixel_ratio = 1.0f);
    void update(std::chrono::nanoseconds elapsed);
    render_result render(render_options options = {});

    bool handle_event(pointer_event& value);
    bool handle_event(wheel_event& value);
    bool handle_event(key_event& value);
    bool handle_event(text_input_event& value);
    // The host's on-screen keyboard visibility and rectangle (logical).
    void set_input_panel_state(bool visible, rect area = {});
    bool handle_event(input_method_event& value);
    bool handle_event(event& value);
    // Thread-safe for producers; delivery occurs on the next owner-thread update.
    // Pointer-bearing user events are rejected because their payload is not owned.
    bool post_event(event value);

    void set_platform_services(embedded_platform_services services);

    void cancel_pointer_sequence();
    bool update_pending() const;

    template <class Item, class... Args>
    ptr<Item> make_content(Args&&... args)
    {
        return invoke([&] {
            auto result = make_ptr<Item>(std::forward<Args>(args)...);
            content_item().add(item::tracking_from(result.get()));
            return result;
        });
    }

    template <class Function>
    decltype(auto) invoke(Function&& function)
    {
        runtime_activation activation{runtime_service()};
        return std::forward<Function>(function)();
    }

    item& content_item();
    item& overlay();
    property<circle::theme>& theme();

    void abandon_context() noexcept;

private:
    runtime& runtime_service();
    void set_raster_target_for_test(unsigned width, unsigned height,
                                    float device_pixel_ratio);
    const void* opengl_device_identity_for_test() const;
    unsigned opengl_preservation_queries_for_test() const;

    struct impl;
    std::unique_ptr<impl> impl_;
    friend struct embedded_view_test_access;
};

} // namespace circle
