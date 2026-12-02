#include "plugin_contract.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#if defined(_WIN32)
#    include <windows.h>
#else
#    include <dlfcn.h>
#endif

namespace {
using delete_textures_fn = void(APIENTRY*)(GLsizei, const GLuint*);
using gen_textures_fn = void(APIENTRY*)(GLsizei, GLuint*);
using bind_texture_fn = void(APIENTRY*)(GLenum, GLuint);
using tex_parameter_fn = void(APIENTRY*)(GLenum, GLenum, GLint);
using tex_image_fn = void(APIENTRY*)(GLenum, GLint, GLint, GLsizei, GLsizei,
                                     GLint, GLenum, GLenum, const void*);
using viewport_fn = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
template <class Function>
Function gl_proc(const char* name)
{
    auto result = reinterpret_cast<Function>(SDL_GL_GetProcAddress(name));
    if (!result)
        throw std::runtime_error(std::string{"missing GL function: "} + name);
    return result;
}

class module
{
public:
    explicit module(const char* path)
    {
#if defined(_WIN32)
        handle_ = LoadLibraryA(path);
#else
        handle_ = dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
        if (!handle_)
            throw std::runtime_error(std::string{"cannot load plugin: "} + path);
        create_ = symbol<create_custom_view_fn>("create_custom_view");
        destroy_ = symbol<destroy_custom_view_fn>("destroy_custom_view");
        view_ = create_();
    }

    ~module()
    {
        if (view_)
            destroy_(view_);
#if defined(_WIN32)
        if (handle_) FreeLibrary(handle_);
#else
        if (handle_) dlclose(handle_);
#endif
    }

    module(const module&) = delete;
    module& operator=(const module&) = delete;
    custom_view& view() { return *view_; }

private:
    template <class Function>
    Function symbol(const char* name)
    {
#if defined(_WIN32)
        auto value = GetProcAddress(handle_, name);
#else
        auto value = dlsym(handle_, name);
#endif
        if (!value)
            throw std::runtime_error(std::string{"missing plugin symbol: "} + name);
        return reinterpret_cast<Function>(value);
    }
#if defined(_WIN32)
    HMODULE handle_{};
#else
    void* handle_{};
#endif
    create_custom_view_fn create_{};
    destroy_custom_view_fn destroy_{};
    custom_view* view_{};
};

struct framebuffer
{
    GLuint name{};
    GLuint texture{};
    PFNGLDELETEFRAMEBUFFERSPROC delete_framebuffers{};
    delete_textures_fn delete_textures{};

    framebuffer(int width, int height)
    {
        const auto gen_textures = gl_proc<gen_textures_fn>("glGenTextures");
        const auto bind_texture = gl_proc<bind_texture_fn>("glBindTexture");
        const auto tex_parameter = gl_proc<tex_parameter_fn>("glTexParameteri");
        const auto tex_image = gl_proc<tex_image_fn>("glTexImage2D");
        const auto gen_framebuffers =
            gl_proc<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers");
        const auto bind_framebuffer =
            gl_proc<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
        const auto attach = gl_proc<PFNGLFRAMEBUFFERTEXTURE2DPROC>(
            "glFramebufferTexture2D");
        const auto status = gl_proc<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(
            "glCheckFramebufferStatus");
        delete_framebuffers =
            gl_proc<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
        delete_textures =
            gl_proc<delete_textures_fn>("glDeleteTextures");
        gen_textures(1, &texture);
        bind_texture(GL_TEXTURE_2D, texture);
        tex_parameter(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        tex_parameter(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        tex_image(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA,
                  GL_UNSIGNED_BYTE, nullptr);
        gen_framebuffers(1, &name);
        bind_framebuffer(GL_FRAMEBUFFER, name);
        attach(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        if (status(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("incomplete plugin test framebuffer");
    }

    ~framebuffer()
    {
        delete_framebuffers(1, &name);
        delete_textures(1, &texture);
    }
};

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void render(custom_view& view, GLuint framebuffer)
{
    gl_proc<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer")(
        GL_FRAMEBUFFER, framebuffer);
    gl_proc<viewport_fn>("glViewport")(0, 0, 64, 48);
    view.on_render();
}
} // namespace

int main(int argc, char** argv)
{
    try
    {
        require(argc == 3, "expected two plugin paths");
        require(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        auto* window = SDL_CreateWindow("multi plugin host", 64, 48,
                                        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        require(window, SDL_GetError());
        auto context = SDL_GL_CreateContext(window);
        require(context, SDL_GetError());
        require(SDL_GL_MakeCurrent(window, context), SDL_GetError());

        auto first = std::make_unique<module>(argv[1]);
        auto second = std::make_unique<module>(argv[2]);
        require(first->view().circle_core_image() != nullptr,
                "first plugin did not resolve circle-core");
        require(first->view().circle_core_image() ==
                    second->view().circle_core_image(),
                "plugins loaded different circle-core images");
        first->view().init(context);
        second->view().init(context);
        first->view().set_size(64, 48);
        second->view().set_size(64, 48);
        {
            framebuffer first_target{64, 48};
            framebuffer second_target{64, 48};
            render(first->view(), first_target.name);
            render(second->view(), second_target.name);
        }
        first->view().on_update(0.05f);
        second->view().on_update(0.025f);
        require(std::abs(first->view().animation_value() - 5.0f) < 0.01f,
                "plugin A clock was not independent");
        require(std::abs(second->view().animation_value() - 5.0f) < 0.01f,
                "plugin B clock was not independent");

        for (int generation = 0; generation < 16; ++generation)
        {
            require(first->view().queue_event(),
                    "plugin A did not queue an event");
            first.reset();
            second->view().on_update(0.001f);
            render(second->view(), 0);
            first = std::make_unique<module>(argv[1]);
            require(first->view().circle_core_image() ==
                        second->view().circle_core_image(),
                    "reloaded plugin resolved a different circle-core image");
            first->view().init(context);
            first->view().set_size(64, 48);
            first->view().on_update(0.01f);
            require(std::abs(first->view().animation_value() - 1.0f) < 0.01f,
                    "reloaded plugin retained an old clock or animation");
            render(first->view(), 0);
        }
        require(std::abs(second->view().animation_value() - 8.2f) < 0.01f,
                "surviving plugin clock changed during reloads");

        for (int generation = 0; generation < 4; ++generation)
        {
            SDL_GL_DestroyContext(context);
            context = SDL_GL_CreateContext(window);
            require(context, SDL_GetError());
            require(SDL_GL_MakeCurrent(window, context), SDL_GetError());
            first->view().init(context);
            second->view().init(context);
            render(first->view(), 0);
            render(second->view(), 0);
        }

        second.reset();
        require(first->view().queue_event(), "plugin A did not queue an event");
        first.reset();
        SDL_GL_DestroyContext(context);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << "\n";
        return 1;
    }
}
