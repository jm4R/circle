#pragma once

#include <circle/export.hpp>

#include <circle/render_target.hpp>
#include <circle/scene.hpp>
#include <circle/screen.hpp>
#include <circle/utils/gfx.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace circle {

namespace detail {
class external_drop;
class web_accessibility;
} // namespace detail

enum class window_flags : std::uint32_t
{
    window = 0,
    frameless_window_hint = 1u << 0,
    window_stays_on_top_hint = 1u << 1,
    window_does_not_accept_focus = 1u << 2,
    fixed_size = 1u << 3,
};

constexpr window_flags operator|(window_flags lhs, window_flags rhs) noexcept
{
    return static_cast<window_flags>(static_cast<std::uint32_t>(lhs) |
                                     static_cast<std::uint32_t>(rhs));
}

constexpr window_flags operator&(window_flags lhs, window_flags rhs) noexcept
{
    return static_cast<window_flags>(static_cast<std::uint32_t>(lhs) &
                                     static_cast<std::uint32_t>(rhs));
}

constexpr window_flags operator~(window_flags value) noexcept
{
    return static_cast<window_flags>(~static_cast<std::uint32_t>(value));
}

enum class window_visibility : std::uint8_t
{
    hidden,
    automatic_visibility,
    windowed,
    minimized,
    maximized,
    full_screen,
};

// QQuickCloseEvent: rejecting it keeps the window open.
struct close_event
{
    bool accepted{true};
};

// A scene presented in a native SDL window and driven by application::exec().
class CIRCLE_API window : public scene
{
public: /*properties*/
    circle::screen screen;
    property<std::string> title;
    property<window_flags> flags{window_flags::window};
    property<window_visibility> visibility{window_visibility::hidden};
    property<int> minimum_width{0};
    property<int> minimum_height{0};

public: /*signals*/
    // The user or close() asks to close the window.
    signal<close_event&> closing;

public:
    explicit window(unsigned w = 600, unsigned h = 800,
                    window_flags flags = window_flags::window);
    ~window() override;

    window& operator=(const window&) = delete;

    std::string renderer_name() const;
    bool hardware_accelerated() const;
    float device_pixel_ratio() const { return ctx_.device_pixel_ratio; }
    gfx::texture snapshot();
    gfx::texture snapshot(float device_pixel_ratio,
                          render_options options = {});
    void show();
    void hide();
    // Emits closing and hides the window unless it was rejected. Returns
    // whether the window is closed.
    bool close();
    void show_minimized();
    void show_maximized();
    void show_normal();
    void show_full_screen();
    bool set_system_move_hit_test(std::function<bool(point)> hit_test);
    bool start_system_move();
    void start_text_input(input_method_hints hints) override;
    void stop_text_input() override;
    void set_text_input_area(rect area) override;
    void set_cursor(cursor_shape shape) override;
    std::string clipboard_text() const override;
    void set_clipboard_text(const std::string& text) override;
    void request_clipboard_text(
        std::function<void(std::string)> receive) const override;
    bool has_asynchronous_clipboard() const override;
    bool show_file_dialog(file_dialog_request request) override;

protected:
    void handle_sdl_event(const gfx::event& event);
    void redraw();

private:
    class sdl_target;
    void refresh_input_panel();
    void apply_visibility(window_visibility mode);
    void apply_minimum_size();
    void refresh_visibility();

    void set_vsync(bool enabled);
    void handle_drop_event(const gfx::event& event);
    void render_if_dirty();
    void on_resized(int w, int h);

private:
    gfx::window_context ctx_;
    interceptor_handle<window_flags> flags_writer_;
    interceptor_handle<window_visibility> visibility_writer_;
    interceptor_handle<int> minimum_width_writer_;
    interceptor_handle<int> minimum_height_writer_;
    std::unique_ptr<sdl_target> target_;
    std::unique_ptr<detail::external_drop> external_drop_;
    std::unique_ptr<detail::web_accessibility> web_accessibility_;
    point last_drop_position_;
    std::function<bool(point)> system_move_hit_test_;
    bool resized_{};
    // Not shown yet or closed; hide() alone does not close a window.
    bool closed_{true};
    bool in_close_{};
    circle::application* application_{};

    friend class ::circle::application;
};

} // namespace circle
