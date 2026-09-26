#pragma once

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/theme.hpp>

#include <vector>

namespace circle {

class render_target;
class scene;

class scene_content_item : public item
{
public:
    explicit scene_content_item(circle::scene& owner) : scene_{owner} {}

    circle::scene* scene() override { return &scene_; }
    const circle::scene* scene() const override { return &scene_; }

private:
    circle::scene& scene_;
};

using window_content_item = scene_content_item;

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
class scene
{
public: /*properties*/
    property<unit> width;
    property<unit> height;
    property<circle::theme> theme{light_theme()};
    ptr<scene_content_item> content_item;
    // Top-level layer rendered and hit-tested above content_item. Popups,
    // menus, tooltips and modal barriers belong here.
    ptr<scene_content_item> overlay;

public: /*signals*/
    // Emitted when the scene goes from up to date to pending; repeated
    // changes before the next render coalesce into one emission.
    signal<> update_requested;
    signal<> frame_rendered;

public:
    explicit scene(unit width = 0, unit height = 0);
    virtual ~scene();

    scene(const scene&) = delete;
    scene& operator=(const scene&) = delete;

    // The SDL window hosting this scene, or nullptr for offscreen and
    // externally hosted scenes.
    circle::window* as_window() const { return window_; }

    bool update_pending() const { return update_pending_; }
    void request_update();

    // Polishes, then renders one frame. A failed or unavailable target
    // leaves the scene pending; changes made while painting keep it pending.
    render_result render(render_target& target, render_options options = {});
    render_result render_if_needed(render_target& target,
                                   render_options options = {});

    // Positions and pixel deltas use logical scene coordinates.
    void send_pointer_event(pointer_event& event);
    void send_wheel_event(wheel_event& event);
    void send_key_event(key_event& event);
    void send_text_input_event(text_input_event& event);
    void send_input_method_event(input_method_event& event);

    // Generic neutral-event entry point used by adapters.
    void send_event(const event& ev);

    item_ptr active_focus_item() const { return focused_item_; }

    // Platform services; no-ops for scenes without a native host.
    virtual void start_text_input() {}
    virtual void stop_text_input() {}
    virtual void set_cursor(const char* /*cursor_name*/) {}

protected:
    item& root() { return *root_; }

    circle::window* window_{};

private:
    void on_key_event(key_event& ev);
    void on_mouse_motion(const event& ev);
    void on_mouse_press(const event& ev);
    void on_mouse_release(const event& ev);
    void on_pointer_cancel();
    void on_mouse_wheel(const event& ev);
    void begin_pointer_handlers(const event& ev, float scene_x, float scene_y);
    void update_pointer_handlers(const event& ev, bool releasing);
    bool request_exclusive(pointer_handler& candidate);
    void restore_update_after_failed_render(bool was_pending);
    void abort_frame(render_target& target, gfx::context& ctx) noexcept;
    void detach_subtree(item& subtree);
    void set_focus(item* new_focus);
    item* focused_item() { return focused_item_.get(); }

private:
    ptr<scene_content_item> root_;
    bool update_pending_{true};
    bool rendering_{};
    item_ptr focused_item_;
    item_ptr mouse_grab_;
    item_ptr hovered_mouse_area_;
    std::vector<tracking_ptr<pointer_handler>> pointer_grabs_;
    tracking_ptr<pointer_handler> exclusive_pointer_grab_;

    friend class item;
};

} // namespace circle
