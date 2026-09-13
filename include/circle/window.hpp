#pragma once

#include <circle/item.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/screen.hpp>
#include <circle/theme.hpp>
#include <circle/utils/gfx.hpp>

namespace circle {

class window
{
public: /*properties*/
    property<unit> width;
    property<unit> height;
    property<circle::theme> theme{light_theme()};
    circle::screen screen;
    ptr<window_content_item> content_item;
    // Top-level layer rendered and hit-tested above content_item. Popups,
    // menus, tooltips and modal barriers belong here.
    ptr<window_content_item> overlay;

    signal<> frame_rendered;

public:
    window(unsigned w = 600, unsigned h = 800);
    ~window();

    window& operator=(const window&) = delete;

    std::string renderer_name() const;
    bool hardware_accelerated() const;
    float device_pixel_ratio() const { return ctx_.device_pixel_ratio; }
    gfx::texture snapshot();
    void show();
    void request_update();
    void start_text_input();
    void stop_text_input();
    void set_cursor(const char* cursor_name);
    item_ptr active_focus_item() const { return focused_item_; }

protected:
    void handle_event(const event& event);
    void redraw();

private:
    void set_vsync(bool enabled);
    void render_if_dirty();
    void on_key_event(const SDL_KeyboardEvent& sev);
    void on_mouse_motion(const event& ev);
    void on_mouse_press(const event& ev);
    void on_mouse_release(const event& ev);
    void on_mouse_wheel(const event& ev);
    void begin_pointer_handlers(const event& ev, float scene_x,
                                float scene_y);
    void update_pointer_handlers(const event& ev, bool releasing);
    bool request_exclusive(pointer_handler& candidate);
    void on_resized(int w, int h);
    void set_focus(item* new_focus);
    item* focused_item() { return focused_item_.get(); }
    const item* focused_item() const { return focused_item_.get(); }

private:
    ptr<window_content_item> scene_item_;
    gfx::window_context ctx_;
    bool dirty_{};
    bool resized_{};
    item_ptr focused_item_;
    item_ptr mouse_grab_;
    item_ptr hovered_mouse_area_;
    std::vector<tracking_ptr<pointer_handler>> pointer_grabs_;
    tracking_ptr<pointer_handler> exclusive_pointer_grab_;

    friend class ::circle::application;
    friend class ::circle::item;
};

} // namespace circle
