#pragma once

#include <circle/export.hpp>

#include <circle/render_target.hpp>
#include <circle/scene.hpp>
#include <circle/screen.hpp>
#include <circle/utils/gfx.hpp>

#include <functional>
#include <memory>

namespace circle {

namespace detail {
class external_drop;
class web_accessibility;
}

// A scene presented in a native SDL window and driven by application::exec().
class CIRCLE_API window : public scene
{
public: /*properties*/
    circle::screen screen;

public:
    window(unsigned w = 600, unsigned h = 800, bool borderless = false);
    ~window() override;

    window& operator=(const window&) = delete;

    std::string renderer_name() const;
    bool hardware_accelerated() const;
    float device_pixel_ratio() const { return ctx_.device_pixel_ratio; }
    gfx::texture snapshot();
    gfx::texture snapshot(float device_pixel_ratio,
                          render_options options = {});
    void show();
    bool borderless() const;
    bool set_borderless(bool borderless);
    bool set_system_move_hit_test(std::function<bool(point)> hit_test);
    bool start_system_move();
    void start_text_input(input_method_hints hints) override;
    void stop_text_input() override;
    void set_text_input_area(rect area) override;
    void set_cursor(const char* cursor_name) override;
    std::string clipboard_text() const override;
    void set_clipboard_text(const std::string& text) override;
    void request_clipboard_text(
        std::function<void(std::string)> receive) const override;
    bool has_asynchronous_clipboard() const override;

protected:
    void handle_sdl_event(const gfx::event& event);
    void redraw();

private:
    class sdl_target;
    void refresh_input_panel();

    void set_vsync(bool enabled);
    void handle_drop_event(const gfx::event& event);
    void render_if_dirty();
    void on_resized(int w, int h);

private:
    gfx::window_context ctx_;
    std::unique_ptr<sdl_target> target_;
    std::unique_ptr<detail::external_drop> external_drop_;
    std::unique_ptr<detail::web_accessibility> web_accessibility_;
    point last_drop_position_;
    std::function<bool(point)> system_move_hit_test_;
    bool resized_{};
    circle::application* application_{};

    friend class ::circle::application;
};

} // namespace circle
