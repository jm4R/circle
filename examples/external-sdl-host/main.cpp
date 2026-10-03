// SDL owns the window, OpenGL context, event loop and presentation.
// The plugin adapter owns one Circle embedded_view and translates host calls.
#include <circle/controls/button.hpp>
#include <circle/controls/text_field.hpp>
#include <circle/embedded_view.hpp>
#include <circle/number_animation.hpp>
#include <circle/rectangle.hpp>
#include <circle/rectangular_glow.hpp>
#include <circle/sdl_input_adapter.hpp>
#include <circle/text.hpp>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using clock_type = std::chrono::steady_clock;
using viewport_fn = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
using bind_framebuffer_fn = void(APIENTRY*)(GLenum, GLuint);

class custom_view
{
public:
    virtual ~custom_view() = default;
    virtual void init(void* context) = 0;
    virtual void set_size(int width, int height, float dpr) = 0;
    virtual void on_update(float seconds) = 0;
    virtual void on_render() = 0;
    virtual void on_event(const SDL_Event& event) = 0;
};

class sdl_host
{
public:
    sdl_host()
    {
        if (!SDL_Init(SDL_INIT_VIDEO))
            throw std::runtime_error(SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                            SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
        window_ = SDL_CreateWindow("Circle embedded_view host", 800, 520,
                                   SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE |
                                       SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!window_) throw std::runtime_error(SDL_GetError());
        context_ = SDL_GL_CreateContext(window_);
        if (!context_ || !SDL_GL_MakeCurrent(window_, context_))
            throw std::runtime_error(SDL_GetError());
        viewport_ = reinterpret_cast<viewport_fn>(
            SDL_GL_GetProcAddress("glViewport"));
        bind_framebuffer_ = reinterpret_cast<bind_framebuffer_fn>(
            SDL_GL_GetProcAddress("glBindFramebuffer"));
        if (!viewport_ || !bind_framebuffer_)
            throw std::runtime_error("Missing OpenGL framebuffer functions");
        SDL_GL_SetSwapInterval(1);
    }

    ~sdl_host()
    {
        if (cursor_) SDL_DestroyCursor(cursor_);
        if (context_) SDL_GL_DestroyContext(context_);
        if (window_) SDL_DestroyWindow(window_);
        SDL_Quit();
    }

    SDL_Window* window() const { return window_; }
    void* context() const { return context_; }
    std::uint32_t window_id() const { return SDL_GetWindowID(window_); }

    void prepare_frame()
    {
        int width{}, height{};
        SDL_GetWindowSizeInPixels(window_, &width, &height);
        bind_framebuffer_(GL_FRAMEBUFFER, 0);
        viewport_(0, 0, std::max(1, width), std::max(1, height));
    }
    void present() { SDL_GL_SwapWindow(window_); }

    void size(int& width, int& height, float& dpr) const
    {
        int pixel_width{}, pixel_height{};
        SDL_GetWindowSize(window_, &width, &height);
        SDL_GetWindowSizeInPixels(window_, &pixel_width, &pixel_height);
        width = std::max(1, width);
        height = std::max(1, height);
        dpr = static_cast<float>(pixel_width) / width;
    }

    void set_cursor(std::string_view name)
    {
        auto type = SDL_SYSTEM_CURSOR_DEFAULT;
        if (name == "text") type = SDL_SYSTEM_CURSOR_TEXT;
        else if (name == "pointer" || name == "hand")
            type = SDL_SYSTEM_CURSOR_POINTER;
        if (cursor_) SDL_DestroyCursor(cursor_);
        cursor_ = SDL_CreateSystemCursor(type);
        if (cursor_) SDL_SetCursor(cursor_);
    }

private:
    SDL_Window* window_{};
    SDL_GLContext context_{};
    SDL_Cursor* cursor_{};
    viewport_fn viewport_{};
    bind_framebuffer_fn bind_framebuffer_{};
};

class circle_plugin_view final : public custom_view
{
public:
    explicit circle_plugin_view(sdl_host& host) : host_{host}
    {
        view_.set_platform_services({
            [&](std::string_view value) { host_.set_cursor(value); },
            [&](bool active) {
                if (active) SDL_StartTextInput(host_.window());
                else SDL_StopTextInput(host_.window());
            },
            [&](circle::rect area) {
                SDL_Rect native{static_cast<int>(area.x),
                                static_cast<int>(area.y),
                                std::max(1, static_cast<int>(area.width)),
                                std::max(1, static_cast<int>(area.height))};
                SDL_SetTextInputArea(host_.window(), &native, 0);
            },
            [] {
                char* value = SDL_GetClipboardText();
                std::string result = value ? value : "";
                SDL_free(value);
                return result;
            },
            [](std::string_view value) {
                SDL_SetClipboardText(std::string{value}.c_str());
            },
        });
    }

    void init(void* context) override
    {
        view_.initialize_opengl(context);
        root_ = view_.make_content<circle::rectangle>();
        auto& background = root_;
        background->width = 800;
        background->height = 520;
        background->color = 0xff172b45;
        auto halo = background->add<circle::rectangular_glow>();
        halo->x = 80;
        halo->y = 90;
        halo->width = 640;
        halo->height = 300;
        halo->corner_radius = 22;
        halo->glow_radius = 28;
        halo->color = 0x664da3ff;
        auto panel = background->add<circle::rectangle>();
        panel->x = 80;
        panel->y = 90;
        panel->width = 640;
        panel->height = 300;
        panel->radius = 22;
        panel->color = 0xff202f46;
        panel->layer.enabled = true;
        auto title = panel->add<circle::text>();
        title->x = 28;
        title->y = 24;
        title->font.pixel_size = 25;
        title->color = 0xffffffff;
        title->value = "One embedded_view, host-owned frame loop";
        auto field = panel->add<circle::text_field>();
        field->x = 28;
        field->y = 92;
        field->width = 390;
        field->height = 44;
        field->placeholder_text = "Cursor, clipboard and IME use host services";
        auto button = panel->add<circle::button>();
        button->x = 28;
        button->y = 166;
        button->width = 220;
        button->height = 44;
        button->text = "Animate";
        animation_ = view_.invoke([&] {
            return circle::make_ptr<circle::number_animation>(halo->rotation);
        });
        animation_->from = -1.5f;
        animation_->to = 1.5f;
        animation_->duration = 700;
        animation_->loops = 2;
        button->clicked += [animation = circle::tracking_ptr<circle::number_animation>{animation_}]() mutable {
            animation->start();
        };
    }

    void set_size(int width, int height, float dpr) override
    {
        logical_width_ = width;
        logical_height_ = height;
        view_.set_size(width, height, dpr);
        root_->width = static_cast<circle::unit>(width);
        root_->height = static_cast<circle::unit>(height);
    }
    void on_update(float seconds) override
    {
        view_.update(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::duration<float>{seconds}));
    }
    void on_render() override { view_.render(); }
    void on_event(const SDL_Event& native) override
    {
        if (native.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            view_.cancel_pointer_sequence();
        auto value = circle::to_circle_event(
            native, {static_cast<float>(logical_width_),
                     static_cast<float>(logical_height_)});
        view_.handle_event(value);
    }

private:
    sdl_host& host_;
    circle::embedded_view view_;
    circle::ptr<circle::rectangle> root_;
    circle::ptr<circle::number_animation> animation_;
    int logical_width_{1};
    int logical_height_{1};
};
} // namespace

int main(int argc, char** argv)
try
{
    const bool smoke =
        argc == 2 && std::string_view{argv[1]} == "--smoke-test";
    sdl_host host;
    std::unique_ptr<custom_view> plugin =
        std::make_unique<circle_plugin_view>(host);
    plugin->init(host.context());
    int width{}, height{};
    float dpr{};
    host.size(width, height, dpr);
    plugin->set_size(width, height, dpr);

    bool running = true;
    auto previous = clock_type::now();
    while (running)
    {
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, 16))
        {
            do
            {
                if (event.type == SDL_EVENT_QUIT ||
                    event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    running = false;
                if (event.type == SDL_EVENT_WINDOW_RESIZED ||
                    event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                    event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED)
                {
                    host.size(width, height, dpr);
                    plugin->set_size(width, height, dpr);
                }
                plugin->on_event(event);
            } while (SDL_PollEvent(&event));
        }
        const auto now = clock_type::now();
        plugin->on_update(std::chrono::duration<float>(now - previous).count());
        previous = now;
        host.prepare_frame();
        plugin->on_render();
        host.present();
        if (smoke) running = false;
    }
    plugin.reset();
    return 0;
}
catch (const std::exception& error)
{
    std::cerr << "external host: " << error.what() << "\n";
    return 1;
}
