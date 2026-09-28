// SDL owns the window, OpenGL context, event loop and presentation. Circle
// receives only a runtime clock, neutral input and the current framebuffer.
#include <circle/controls/button.hpp>
#include <circle/controls/menu.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/number_animation.hpp>
#include <circle/opengl.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_glow.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>
#include <circle/sdl_input_adapter.hpp>
#include <circle/text.hpp>
#include <circle/timer.hpp>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

#include <string_view>
namespace {

using namespace circle;
using clock_type = std::chrono::steady_clock;

using get_integer_fn = void(APIENTRY*)(GLenum, GLint*);
using is_enabled_fn = GLboolean(APIENTRY*)(GLenum);
using enable_fn = void(APIENTRY*)(GLenum);
using disable_fn = void(APIENTRY*)(GLenum);
using viewport_fn = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
using scissor_fn = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
using bind_framebuffer_fn = void(APIENTRY*)(GLenum, GLuint);
using flush_fn = void(APIENTRY*)();

template <typename Function>
Function load_gl(const char* name)
{
    const auto proc = SDL_GL_GetProcAddress(name);
    if (!proc)
        throw std::runtime_error(std::string{"Missing OpenGL function: "} + name);
    return reinterpret_cast<Function>(proc);
}

class sdl_guard
{
public:
    sdl_guard()
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(SDL_GetError());
    }

    ~sdl_guard() { SDL_Quit(); }
};

class sdl_gl_host
{
public:
    sdl_gl_host()
    {
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                            SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);

        window_ = SDL_CreateWindow("Circle in an external SDL host", 800, 520,
                                   SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                       SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!window_)
            throw std::runtime_error(SDL_GetError());

        context_ = SDL_GL_CreateContext(window_);
        if (!context_)
            throw std::runtime_error(SDL_GetError());
        if (!make_current())
            throw std::runtime_error(SDL_GetError());

        get_integer_ = load_gl<get_integer_fn>("glGetIntegerv");
        is_enabled_ = load_gl<is_enabled_fn>("glIsEnabled");
        enable_ = load_gl<enable_fn>("glEnable");
        disable_ = load_gl<disable_fn>("glDisable");
        viewport_ = load_gl<viewport_fn>("glViewport");
        scissor_ = load_gl<scissor_fn>("glScissor");
        bind_framebuffer_ =
            load_gl<bind_framebuffer_fn>("glBindFramebuffer");
        flush_ = load_gl<flush_fn>("glFlush");

        SDL_GL_SetSwapInterval(1);
    }

    ~sdl_gl_host()
    {
        valid_ = false;
        if (cursor_)
            SDL_DestroyCursor(cursor_);
        if (context_)
            SDL_GL_DestroyContext(context_);
        if (window_)
            SDL_DestroyWindow(window_);
    }

    sdl_gl_host(const sdl_gl_host&) = delete;
    sdl_gl_host& operator=(const sdl_gl_host&) = delete;

    SDL_Window* window() const { return window_; }
    std::uint32_t window_id() const { return SDL_GetWindowID(window_); }
    bool valid() const { return valid_; }

    bool make_current()
    {
        return valid_ && SDL_GL_MakeCurrent(window_, context_);
    }

    void clear_current() { SDL_GL_MakeCurrent(window_, nullptr); }

    size logical_size() const
    {
        int width{}, height{};
        SDL_GetWindowSize(window_, &width, &height);
        return {static_cast<float>(std::max(1, width)),
                static_cast<float>(std::max(1, height))};
    }

    external_opengl_framebuffer framebuffer() const
    {
        int logical_width{}, logical_height{}, pixel_width{}, pixel_height{};
        SDL_GetWindowSize(window_, &logical_width, &logical_height);
        SDL_GetWindowSizeInPixels(window_, &pixel_width, &pixel_height);

        int samples{}, stencil{};
        SDL_GL_GetAttribute(SDL_GL_MULTISAMPLESAMPLES, &samples);
        SDL_GL_GetAttribute(SDL_GL_STENCIL_SIZE, &stencil);
        const auto dpr = logical_width > 0
                             ? static_cast<float>(pixel_width) / logical_width
                             : 1.0f;
        return {0,
                static_cast<std::uint32_t>(std::max(1, pixel_width)),
                static_cast<std::uint32_t>(std::max(1, pixel_height)),
                std::max(0.01f, dpr),
                static_cast<std::uint32_t>(std::max(0, samples)),
                static_cast<std::uint32_t>(std::max(0, stencil))};
    }

    external_opengl_context_descriptor descriptor()
    {
        external_opengl_context_descriptor result;
        result.user_data = this;
        result.make_current = [](void* data) {
            return static_cast<sdl_gl_host*>(data)->make_current();
        };
        result.get_proc_address = [](void*, const char* name) {
            return reinterpret_cast<opengl_proc>(
                SDL_GL_GetProcAddress(name));
        };
        result.is_valid = [](void* data) {
            return static_cast<sdl_gl_host*>(data)->valid();
        };
        result.clear_current = [](void* data) {
            static_cast<sdl_gl_host*>(data)->clear_current();
        };
        result.submit = [](void* data) {
            static_cast<sdl_gl_host*>(data)->flush_();
        };
        result.save_state = [](void* data) {
            static_cast<sdl_gl_host*>(data)->save_state();
        };
        result.restore_state = [](void* data) {
            static_cast<sdl_gl_host*>(data)->restore_state();
        };
        result.identity =
            static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(
                context_));
        result.renderer_name = "SDL host OpenGL";
        return result;
    }

    void present()
    {
        if (!make_current())
            throw std::runtime_error(SDL_GetError());
        SDL_GL_SwapWindow(window_);
    }

    void start_text_input() { SDL_StartTextInput(window_); }
    void stop_text_input() { SDL_StopTextInput(window_); }

    void set_text_input_area(rect area)
    {
        SDL_Rect native{static_cast<int>(std::floor(area.x)),
                        static_cast<int>(std::floor(area.y)),
                        std::max(1, static_cast<int>(std::ceil(area.width))),
                        std::max(1, static_cast<int>(std::ceil(area.height)))};
        SDL_SetTextInputArea(window_, &native, 0);
    }

    void set_cursor(const char* name)
    {
        SDL_SystemCursor type = SDL_SYSTEM_CURSOR_DEFAULT;
        if (std::strcmp(name, "text") == 0)
            type = SDL_SYSTEM_CURSOR_TEXT;
        else if (std::strcmp(name, "pointer") == 0 ||
                 std::strcmp(name, "hand") == 0)
            type = SDL_SYSTEM_CURSOR_POINTER;
        else if (std::strcmp(name, "crosshair") == 0)
            type = SDL_SYSTEM_CURSOR_CROSSHAIR;
        else if (std::strcmp(name, "size_horizontal") == 0)
            type = SDL_SYSTEM_CURSOR_EW_RESIZE;
        else if (std::strcmp(name, "size_vertical") == 0)
            type = SDL_SYSTEM_CURSOR_NS_RESIZE;
        else if (std::strcmp(name, "size_all") == 0)
            type = SDL_SYSTEM_CURSOR_MOVE;

        if (cursor_ && cursor_type_ == type)
            return;
        if (cursor_)
            SDL_DestroyCursor(cursor_);
        cursor_ = SDL_CreateSystemCursor(type);
        cursor_type_ = type;
        if (cursor_)
            SDL_SetCursor(cursor_);
    }

private:
    void set_enabled(GLenum capability, bool enabled)
    {
        (enabled ? enable_ : disable_)(capability);
    }

    void save_state()
    {
        get_integer_(GL_FRAMEBUFFER_BINDING, &saved_framebuffer_);
        get_integer_(GL_VIEWPORT, saved_viewport_.data());
        get_integer_(GL_SCISSOR_BOX, saved_scissor_.data());
        saved_blend_ = is_enabled_(GL_BLEND);
        saved_scissor_test_ = is_enabled_(GL_SCISSOR_TEST);
        saved_stencil_test_ = is_enabled_(GL_STENCIL_TEST);
    }

    void restore_state()
    {
        bind_framebuffer_(GL_FRAMEBUFFER,
                          static_cast<GLuint>(saved_framebuffer_));
        viewport_(saved_viewport_[0], saved_viewport_[1],
                  saved_viewport_[2], saved_viewport_[3]);
        scissor_(saved_scissor_[0], saved_scissor_[1], saved_scissor_[2],
                 saved_scissor_[3]);
        set_enabled(GL_BLEND, saved_blend_);
        set_enabled(GL_SCISSOR_TEST, saved_scissor_test_);
        set_enabled(GL_STENCIL_TEST, saved_stencil_test_);
    }

    SDL_Window* window_{};
    SDL_GLContext context_{};
    SDL_Cursor* cursor_{};
    SDL_SystemCursor cursor_type_{SDL_SYSTEM_CURSOR_DEFAULT};
    bool valid_{true};

    get_integer_fn get_integer_{};
    is_enabled_fn is_enabled_{};
    enable_fn enable_{};
    disable_fn disable_{};
    viewport_fn viewport_{};
    scissor_fn scissor_{};
    bind_framebuffer_fn bind_framebuffer_{};
    flush_fn flush_{};

    GLint saved_framebuffer_{};
    std::array<GLint, 4> saved_viewport_{};
    std::array<GLint, 4> saved_scissor_{};
    bool saved_blend_{};
    bool saved_scissor_test_{};
    bool saved_stencil_test_{};
};

class embedded_scene final : public scene
{
public:
    embedded_scene(runtime& runtime, sdl_gl_host& host, size extent)
        : scene{runtime, extent.width, extent.height}, host_{host}
    {
    }

    void start_text_input() override { host_.start_text_input(); }
    void stop_text_input() override { host_.stop_text_input(); }
    void set_text_input_area(rect area) override
    {
        host_.set_text_input_area(area);
    }
    void set_cursor(const char* name) override { host_.set_cursor(name); }

private:
    sdl_gl_host& host_;
};

int wait_timeout_ms(const runtime_step_result& state, bool frame_requested)
{
    if (frame_requested)
        return 0;
    if (state.continuous_frames)
        return 16;
    if (!state.next_timer)
        return -1;
    return static_cast<int>(std::min<std::int64_t>(
        state.next_timer->count(), std::numeric_limits<int>::max()));
}

} // namespace

int main(int argc, char** argv)
try
{
    const bool smoke_test =
        argc == 2 && std::string_view{argv[1]} == "--smoke-test";
    sdl_guard sdl;
    sdl_gl_host host;
    runtime circle_runtime;
    external_opengl_device device{host.descriptor()};
    external_opengl_target target{device, host.framebuffer()};
    embedded_scene ui{circle_runtime, host, host.logical_size()};

    auto background = ui.content_item->add<rectangle>();
    background->anchors.fill(background->parent);
    background->gradient =
        gradient{gradient::vertical, {{0, 0x101827}, {1, 0x172b45}}};

    auto halo = ui.content_item->add<rectangular_glow>();
    halo->x = 54;
    halo->y = 74;
    halo->width = 692;
    halo->height = 330;
    halo->corner_radius = 22;
    halo->glow_radius = 28;
    halo->spread = 2;
    halo->color = 0x664da3ff;
    halo->cached = true;

    auto panel = ui.content_item->add<rectangle>();
    panel->x = 54;
    panel->y = 74;
    panel->width = 692;
    panel->height = 330;
    panel->radius = 22;
    panel->color = 0xf0202f46;
    panel->layer.enabled = true;

    auto title = panel->add<text>();
    title->x = 30;
    title->y = 26;
    title->font.pixel_size = 26;
    title->color = 0xffffffff;
    title->value = "Circle embedded in a host event loop";

    auto description = panel->add<text>();
    description->x = 30;
    description->y = 70;
    description->font.pixel_size = 14;
    description->color = 0xffa9bfd7;
    description->value =
        "SDL owns the window/context. Circle renders into its framebuffer.";

    auto field = panel->add<text_field>();
    field->x = 30;
    field->y = 122;
    field->width = 420;
    field->height = 44;
    field->placeholder_text = "Click and type; IME preedit is supported";

    auto menu_button = panel->add<button>();
    menu_button->x = 30;
    menu_button->y = 192;
    menu_button->width = 190;
    menu_button->height = 44;
    menu_button->text = "Open host-loop menu";

    auto animate_button = panel->add<button>();
    animate_button->x = 240;
    animate_button->y = 192;
    animate_button->width = 190;
    animate_button->height = 44;
    animate_button->text = "Run animation";

    auto status = panel->add<text>();
    status->x = 30;
    status->y = 270;
    status->font.pixel_size = 14;
    status->color = 0xff87e6b0;
    status->value = "Waiting for input";

    auto popup = ui.content_item->add<menu>();
    popup->add_item("Circle popup in the scene overlay");
    auto close_item = popup->add_item("Close menu");
    menu_button->clicked.connect(
        [popup, menu_button]() mutable { popup->open_below(*menu_button, 8); });
    close_item->triggered.connect([status]() mutable {
        status->value = "Popup event routed by the external host";
    });

    number_animation pulse{halo->rotation};
    pulse.from = -1.5f;
    pulse.to = 1.5f;
    pulse.duration = 700;
    pulse.loops = 2;
    animate_button->clicked.connect([&] {
        status->value = "Host runtime is advancing a Circle animation";
        pulse.start();
    });
    pulse.finished.connect(
        [halo, status]() mutable {
            halo->rotation = 0;
            status->value = "Animation completed without application::exec()";
        });

    timer heartbeat{circle_runtime};
    heartbeat.interval = 4000;
    heartbeat.repeat = true;
    heartbeat.triggered.connect([status]() mutable {
        status->value = "Circle timer fired inside the host event loop";
    });
    heartbeat.start();

    bool running = true;
    bool frame_requested = true;
    ui.update_requested.connect([&] { frame_requested = true; });
    circle_runtime.wake_requested.connect([&] { frame_requested = true; });
    circle_runtime.continuous_render_changed.connect(
        [&](bool active) { frame_requested = frame_requested || active; });

    auto previous = clock_type::now();
    while (running)
    {
        SDL_Event event;
        const auto timeout =
            wait_timeout_ms(circle_runtime.state(), frame_requested);
        const bool received =
            timeout < 0 ? SDL_WaitEvent(&event)
                        : SDL_WaitEventTimeout(&event, timeout);

        auto dispatch = [&](const SDL_Event& native) {
            if (native.type == SDL_EVENT_QUIT ||
                (native.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                 native.window.windowID == host.window_id()))
            {
                running = false;
                return;
            }

            if (native.type == SDL_EVENT_WINDOW_FOCUS_LOST &&
                native.window.windowID == host.window_id())
            {
                ui.cancel_pointer_sequence();
            }

            if ((native.type == SDL_EVENT_WINDOW_RESIZED ||
                 native.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                 native.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED ||
                 native.type == SDL_EVENT_WINDOW_EXPOSED) &&
                native.window.windowID == host.window_id())
            {
                const auto extent = host.logical_size();
                ui.width = extent.width;
                ui.height = extent.height;
                target.set_framebuffer(host.framebuffer());
                ui.request_update();
            }

            const auto event_window = sdl_input_window_id(native);
            if (event_window == 0 || event_window == host.window_id())
                send_sdl_input_event(ui, native);
        };

        if (received)
            dispatch(event);
        while (SDL_PollEvent(&event))
            dispatch(event);

        const auto now = clock_type::now();
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                now - previous);
        circle_runtime.advance(elapsed);
        previous += elapsed;

        if (circle_runtime.continuous_frames_requested())
            frame_requested = true;

        if (running && frame_requested)
        {
            frame_requested = false;
            if (ui.render_if_needed(target) == render_result::rendered)
            {
                host.present();
                if (smoke_test)
                    running = false;
            }
        }
    }

    device.invalidate();
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << "Circle external host: " << error.what() << '\n';
    return 1;
}
