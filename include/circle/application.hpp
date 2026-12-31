#pragma once

#include <circle/export.hpp>

#include <circle/event.hpp>
#include <circle/fwd.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>
#include <circle/runtime.hpp>
#include <circle/utils/gfx.hpp>

#include <chrono>
#include <vector>

namespace circle {

enum class sdl_ownership
{
    initialize_and_quit,
    externally_managed
};

// Qt::ApplicationState.
enum class application_state
{
    suspended,
    hidden,
    inactive,
    active
};

struct application_options
{
    sdl_ownership sdl{sdl_ownership::initialize_and_quit};
};

class CIRCLE_API application_base
{
public:
    explicit application_base(application_options options);
    ~application_base();

private:
    bool owns_sdl_{};
};

class CIRCLE_API application : private application_base, public runtime
{
public:
    // QML Application.state. Mobile platforms report background/foreground
    // transitions; desktops report whether any window has keyboard focus.
    readonly_property<circle::application_state, application> application_state{
        circle::application_state::active};

    // Closing or destroying the last visible window ends exec(). Hiding it
    // does not.
    property<bool> quit_on_last_window_closed{true};

    signal<> last_window_closed;

    explicit application(application_options options = {});
    ~application();

    application& operator=(application&&) = delete;

    // On Emscripten, exec() hands the loop to the browser and never returns;
    // quit() then stops the loop and exits the wasm program.
    int exec();
    // Closes the windows that are still open, then ends exec(). A window that
    // rejects closing cancels this.
    void quit();

    bool post_event(event ev);

    signal<> before_frame;

    void set_vsync(bool enabled);

    static application* current();

private:
    void process_frame(bool wait_for_event);
    void handle_sdl_event(const gfx::event& event);
    bool has_window(const window* candidate) const;
    bool close_windows();
    void window_closed();

    std::vector<window*> windows_;
    scoped_connection wake_connection_;
    scoped_connection continuous_connection_;
    std::chrono::steady_clock::time_point last_step_;
    bool quit_{false};
    bool executing_{false};

    friend class window;
    friend struct application_test_access;
};

} // namespace circle
