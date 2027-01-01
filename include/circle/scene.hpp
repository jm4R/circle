#pragma once

#include <circle/export.hpp>

#include <circle/item.hpp>
#include <circle/platform_services.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/theme.hpp>

#include <cstdint>
#include <functional>
#include <list>
#include <optional>
#include <utility>
#include <vector>

namespace circle {
namespace detail {
struct sdl_input_adapter;
}

class render_target;
class scene;
class accessibility_adapter;
struct accessible_node;
enum class accessible_action : std::uint32_t;

class CIRCLE_API scene_content_item : public item
{
public:
    explicit scene_content_item(circle::scene& owner) : scene_{owner} {}

    circle::scene* scene() override { return &scene_; }
    const circle::scene* scene() const override { return &scene_; }

private:
    circle::scene& scene_;
};

enum class render_background
{
    theme,
    transparent,
    preserve
};

struct render_options
{
    render_background background{render_background::theme};
};

enum class render_result
{
    rendered,
    up_to_date,
    target_unavailable,
    busy
};

// Logical host of an item tree: size, theme, overlay, focus, input routing and
// invalidation. It renders into any render_target and never owns a platform
// window; circle::window is the SDL-backed scene.
class CIRCLE_API scene
{
public: /*properties*/
    property<unit> width;
    property<unit> height;
    property<circle::theme> theme{light_theme()};

private:
    ptr<scene_content_item> content_item_;
    // Top-level layer rendered and hit-tested above content_item. Popups,
    // menus, tooltips and modal barriers belong here.
    ptr<scene_content_item> overlay_;

public: /*properties*/
    // Qt.inputMethod.visible / keyboardRectangle, as reported by the host.
    readonly_property<bool, scene> input_panel_visible{false};
    readonly_property<rect, scene> input_panel_rectangle;

public: /*signals*/
    // Emitted when the scene goes from up to date to pending; repeated
    // changes before the next render coalesce into one emission.
    signal<> update_requested;
    signal<> frame_rendered;

public:
    explicit scene(unit width = 0, unit height = 0);
    scene(circle::runtime& runtime, unit width, unit height);
    virtual ~scene();

    scene(const scene&) = delete;
    scene& operator=(const scene&) = delete;

    const ptr<scene_content_item>& content_item() const noexcept
    {
        return content_item_;
    }
    const ptr<scene_content_item>& overlay() const noexcept { return overlay_; }

    // The SDL window hosting this scene, or nullptr for offscreen and
    // externally hosted scenes.
    circle::window* as_window() const { return window_; }
    circle::runtime& runtime_service() const { return *runtime_; }

    bool update_pending() const { return update_pending_; }
    void request_update();

    // Polishes, then renders one frame. A failed or unavailable target
    // leaves the scene pending; changes made while painting keep it pending.
    render_result render(render_target& target, render_options options = {});
    render_result render_if_needed(render_target& target,
                                   render_options options = {});
    // Captures through the same top-level frame path into a CPU-backed
    // texture. GPU hosts can render directly into a texture or FBO target.
    gfx::texture snapshot(float device_pixel_ratio = 1.0f,
                          render_options options = {});

    // Positions and pixel deltas use logical scene coordinates.
    void send_pointer_event(pointer_event& event);
    void send_wheel_event(wheel_event& event);
    void send_key_event(key_event& event);
    void send_text_input_event(text_input_event& event);
    void send_input_method_event(input_method_event& event);

    // Generic neutral-event entry point used by adapters.
    void send_event(event& ev);
    void send_event(event&& ev) { send_event(ev); }
    // Ends the active pointer sequence whatever its ID. Call it when the host
    // loses a gesture, e.g. on focus loss, so later presses are not rejected.
    void cancel_pointer_sequence();

    item_ptr active_focus_item() const { return focused_item_; }

    // State of the focused editor for an input method, refreshed before every
    // presented frame; `enabled` is false when nothing edits text.
    const input_method_state& input_method_query() const
    {
        return input_method_state_;
    }

    // Reported by the host: whether an on-screen input panel (virtual
    // keyboard) is shown, and where, in logical scene coordinates.
    void set_input_panel_state(bool visible, rect area = {});
    // Moves active focus along the Tab chain, as Tab/Shift+Tab do when no
    // item accepts the key. Returns false when there is no candidate.
    bool move_focus(bool forward = true);

    // Semantic tree of visible items, rooted at a pane covering the scene.
    accessible_node accessibility_tree() const;
    // Performs an assistive-technology action on an item of this scene, or on
    // the part of it that its accessible_node names.
    bool perform_accessibility_action(item& target, accessible_action action,
                                      int part = -1);
    // Non-owning; the adapter must outlive its registration. Passing nullptr
    // detaches the current adapter.
    void set_accessibility_adapter(circle::accessibility_adapter* adapter);
    circle::accessibility_adapter* accessibility_adapter() const
    {
        return accessibility_adapter_;
    }

    // Replaces all services of the host. A window starts with those of SDL; to
    // change one of them, copy platform_services() first.
    void set_platform_services(circle::platform_services services);
    const circle::platform_services& platform_services() const
    {
        return platform_services_;
    }

    // These use the platform services and do nothing without them.
    void start_text_input(input_method_hints hints);
    void stop_text_input();
    std::string clipboard_text() const;
    void set_clipboard_text(const std::string& text);
    // Passes the text on now or, with an asynchronous clipboard, later.
    void request_clipboard_text(std::function<void(std::string)> receive) const;
    bool has_asynchronous_clipboard() const;
    // Returns false without showing anything when the host has no dialogs.
    bool show_file_dialog(file_dialog_request request);
    // Runs an operating-system drag for drag_type automatic and returns its
    // drop action, or nothing when the host cannot (Circle then drags
    // internally). SDL windows cannot start platform drags.
    std::optional<drop_action>
        start_platform_drag(const platform_drag_request& request);

protected:
    item& root() { return *root_; }
    // Renders without consuming a pending update or emitting
    // frame_rendered; throws when the frame cannot be produced.
    void render_snapshot(render_target& target, render_options options = {});

    circle::window* window_{};

private:
    // One active press-to-release sequence of a pointing device and ID,
    // with the item and pointer handlers that grabbed it.
    struct pointer_route
    {
        pointer_device_type device{};
        std::uint64_t id{};
        item_ptr item_grab;
        std::vector<tracking_ptr<pointer_handler>> handlers;
        tracking_ptr<pointer_handler> exclusive;
        bool consumed{};
    };

    // Snapshots render the same tree but leave presentation state alone.
    enum class frame_kind
    {
        presentation,
        snapshot
    };
    render_result render_frame(render_target& target, render_options options,
                               frame_kind kind);
    void route_pointer_event(event& ev);
    void update_input_method_area();
    void set_cursor(cursor_shape shape);
    void on_key_event(key_event& ev);
    bool dispatch_mnemonic(const key_event& ev);
    void on_mouse_motion(event& ev, pointer_route* route);
    bool update_hover(bool deliver_motion);
    void on_mouse_press(event& ev, pointer_route& route);
    void on_mouse_release(event& ev, pointer_route& route);
    pointer_route* find_route(pointer_device_type device, std::uint64_t id);
    void erase_route(const pointer_route& route);
    bool grabbed_by_route(const item* candidate) const;
    void cancel_route(pointer_route& route);
    void cancel_route_state(pointer_route& route);
    void on_mouse_wheel(event& ev);
    void begin_pointer_handlers(event& ev, pointer_route& route, float scene_x,
                                float scene_y);
    void update_pointer_handlers(event& ev, pointer_route& route,
                                 bool releasing);
    bool request_exclusive(pointer_route& route, pointer_handler& candidate);
    void restore_update_after_failed_render(bool was_pending);
    void abort_frame(render_target& target, gfx::context& ctx) noexcept;
    void detach_subtree(item& subtree, const item_ptr* destroying = nullptr);
    void set_active_focus(item* target, circle::focus_reason reason);
    void enqueue_polish(item& value);
    void flush_accessibility();
    void invalidate_accessibility();
    void drain_polish_queue();

private:
    ptr<scene_content_item> root_;
    circle::platform_services platform_services_;
    circle::runtime* runtime_{};
    bool update_pending_{true};
    bool rendering_{};
    // A list keeps route references valid while events are being delivered.
    std::list<pointer_route> pointer_routes_;
    std::vector<std::pair<std::uint64_t, mouse_buttons>> mouse_button_states_;
    std::optional<rect> input_method_area_;
    input_method_state input_method_state_;
    item_ptr focused_item_;
    std::uint64_t pointer_generation_{};
    std::vector<item_ptr> hovered_items_;
    std::optional<pointer_event> hover_pointer_;
    bool hover_dirty_{true};
    std::vector<tracking_ptr<item>> polish_queue_;
    circle::accessibility_adapter* accessibility_adapter_{};
    bool accessibility_dirty_{true};

    friend class item;
    friend struct detail::sdl_input_adapter;
};

} // namespace circle
