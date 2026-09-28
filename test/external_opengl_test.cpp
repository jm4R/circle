#include <catch2/catch.hpp>

#include <circle/application.hpp>
#include <circle/opengl.hpp>
#include <circle/rectangle.hpp>
#include <circle/scene.hpp>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

using namespace circle;

namespace {

using PFNGLGETINTEGERVPROC = void(APIENTRY*)(GLenum, GLint*);
using PFNGLISENABLEDPROC = GLboolean(APIENTRY*)(GLenum);
using PFNGLENABLEPROC = void(APIENTRY*)(GLenum);
using PFNGLDISABLEPROC = void(APIENTRY*)(GLenum);
using PFNGLVIEWPORTPROC =
    void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
using PFNGLSCISSORPROC = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
using PFNGLFLUSHPROC = void(APIENTRY*)();
using PFNGLGENTEXTURESPROC = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETETEXTURESPROC = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDTEXTUREPROC = void(APIENTRY*)(GLenum, GLuint);
using PFNGLTEXPARAMETERIPROC = void(APIENTRY*)(GLenum, GLenum, GLint);
using PFNGLTEXIMAGE2DPROC = void(APIENTRY*)(GLenum, GLint, GLint, GLsizei,
                                          GLsizei, GLint, GLenum, GLenum,
                                          const void*);

template <typename Function>
Function load_gl(const char* name)
{
    const auto proc = SDL_GL_GetProcAddress(name);
    if (!proc)
        throw std::runtime_error(std::string{"Missing OpenGL function: "} + name);
    return reinterpret_cast<Function>(proc);
}

struct gl_host
{
    SDL_Window* window{};
    SDL_GLContext context{};
    bool alive{true};
    int saves{}, restores{}, submits{};

    PFNGLGETINTEGERVPROC get_integer{};
    PFNGLISENABLEDPROC is_enabled{};
    PFNGLENABLEPROC enable{};
    PFNGLDISABLEPROC disable{};
    PFNGLVIEWPORTPROC viewport{};
    PFNGLSCISSORPROC scissor{};
    PFNGLFLUSHPROC flush{};
    PFNGLGENFRAMEBUFFERSPROC gen_framebuffers{};
    PFNGLDELETEFRAMEBUFFERSPROC delete_framebuffers{};
    PFNGLBINDFRAMEBUFFERPROC bind_framebuffer{};
    PFNGLCHECKFRAMEBUFFERSTATUSPROC check_framebuffer{};
    PFNGLFRAMEBUFFERTEXTURE2DPROC framebuffer_texture{};
    PFNGLGENTEXTURESPROC gen_textures{};
    PFNGLDELETETEXTURESPROC delete_textures{};
    PFNGLBINDTEXTUREPROC bind_texture{};
    PFNGLTEXPARAMETERIPROC texture_parameter{};
    PFNGLTEXIMAGE2DPROC texture_image{};

    GLint saved_framebuffer{};
    std::array<GLint, 4> saved_viewport{}, saved_scissor{};
    bool saved_blend{}, saved_scissor_test{}, saved_stencil_test{};

    gl_host()
    {
        SDL_GL_ResetAttributes();
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                            SDL_GL_CONTEXT_PROFILE_CORE);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        window = SDL_CreateWindow("external OpenGL test", 64, 48,
                                  SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        REQUIRE(window);
        context = SDL_GL_CreateContext(window);
        REQUIRE(context);
        REQUIRE(make_current());

        get_integer = load_gl<PFNGLGETINTEGERVPROC>("glGetIntegerv");
        is_enabled = load_gl<PFNGLISENABLEDPROC>("glIsEnabled");
        enable = load_gl<PFNGLENABLEPROC>("glEnable");
        disable = load_gl<PFNGLDISABLEPROC>("glDisable");
        viewport = load_gl<PFNGLVIEWPORTPROC>("glViewport");
        scissor = load_gl<PFNGLSCISSORPROC>("glScissor");
        flush = load_gl<PFNGLFLUSHPROC>("glFlush");
        gen_framebuffers =
            load_gl<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers");
        delete_framebuffers =
            load_gl<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
        bind_framebuffer =
            load_gl<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
        check_framebuffer = load_gl<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(
            "glCheckFramebufferStatus");
        framebuffer_texture = load_gl<PFNGLFRAMEBUFFERTEXTURE2DPROC>(
            "glFramebufferTexture2D");
        gen_textures = load_gl<PFNGLGENTEXTURESPROC>("glGenTextures");
        delete_textures =
            load_gl<PFNGLDELETETEXTURESPROC>("glDeleteTextures");
        bind_texture = load_gl<PFNGLBINDTEXTUREPROC>("glBindTexture");
        texture_parameter =
            load_gl<PFNGLTEXPARAMETERIPROC>("glTexParameteri");
        texture_image = load_gl<PFNGLTEXIMAGE2DPROC>("glTexImage2D");
    }

    ~gl_host()
    {
        alive = false;
        if (context)
            SDL_GL_DestroyContext(context);
        if (window)
            SDL_DestroyWindow(window);
    }

    bool make_current()
    {
        return alive && SDL_GL_MakeCurrent(window, context);
    }

    void set_enabled(GLenum capability, bool value)
    {
        (value ? enable : disable)(capability);
    }

    void save()
    {
        ++saves;
        get_integer(GL_FRAMEBUFFER_BINDING, &saved_framebuffer);
        get_integer(GL_VIEWPORT, saved_viewport.data());
        get_integer(GL_SCISSOR_BOX, saved_scissor.data());
        saved_blend = is_enabled(GL_BLEND);
        saved_scissor_test = is_enabled(GL_SCISSOR_TEST);
        saved_stencil_test = is_enabled(GL_STENCIL_TEST);
    }

    void restore()
    {
        ++restores;
        bind_framebuffer(GL_FRAMEBUFFER,
                         static_cast<GLuint>(saved_framebuffer));
        viewport(saved_viewport[0], saved_viewport[1], saved_viewport[2],
                 saved_viewport[3]);
        scissor(saved_scissor[0], saved_scissor[1], saved_scissor[2],
                saved_scissor[3]);
        set_enabled(GL_BLEND, saved_blend);
        set_enabled(GL_SCISSOR_TEST, saved_scissor_test);
        set_enabled(GL_STENCIL_TEST, saved_stencil_test);
    }

    static bool make_current_callback(void* data)
    {
        return static_cast<gl_host*>(data)->make_current();
    }
    static opengl_proc get_proc_callback(void*, const char* name)
    {
        return reinterpret_cast<opengl_proc>(SDL_GL_GetProcAddress(name));
    }
    static bool valid_callback(void* data)
    {
        return static_cast<gl_host*>(data)->alive;
    }
    static void submit_callback(void* data)
    {
        auto& host = *static_cast<gl_host*>(data);
        ++host.submits;
        host.flush();
    }
    static void save_callback(void* data)
    {
        static_cast<gl_host*>(data)->save();
    }
    static void restore_callback(void* data)
    {
        static_cast<gl_host*>(data)->restore();
    }
};

struct gl_attachment
{
    gl_host& host;
    GLuint framebuffer{}, texture{};
    int width{}, height{};

    gl_attachment(gl_host& host, int width, int height)
        : host{host}, width{width}, height{height}
    {
        REQUIRE(host.make_current());
        host.gen_textures(1, &texture);
        host.bind_texture(GL_TEXTURE_2D, texture);
        host.texture_parameter(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        host.texture_parameter(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        host.texture_image(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0,
                           GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        host.gen_framebuffers(1, &framebuffer);
        host.bind_framebuffer(GL_FRAMEBUFFER, framebuffer);
        host.framebuffer_texture(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                 GL_TEXTURE_2D, texture, 0);
        REQUIRE(host.check_framebuffer(GL_FRAMEBUFFER) ==
                GL_FRAMEBUFFER_COMPLETE);
        host.bind_framebuffer(GL_FRAMEBUFFER, 0);
    }

    ~gl_attachment()
    {
        if (!host.make_current())
            return;
        host.delete_framebuffers(1, &framebuffer);
        host.delete_textures(1, &texture);
    }

    external_opengl_framebuffer descriptor(float dpr = 1.0f) const
    {
        return {framebuffer, static_cast<std::uint32_t>(width),
                static_cast<std::uint32_t>(height), dpr};
    }
};

external_opengl_context_descriptor device_descriptor(gl_host& host)
{
    external_opengl_context_descriptor result;
    result.user_data = &host;
    result.make_current = &gl_host::make_current_callback;
    result.get_proc_address = &gl_host::get_proc_callback;
    result.is_valid = &gl_host::valid_callback;
    result.submit = &gl_host::submit_callback;
    result.save_state = &gl_host::save_callback;
    result.restore_state = &gl_host::restore_callback;
    result.identity = 0xC1A0;
    result.renderer_name = "test host OpenGL";
    return result;
}

} // namespace

TEST_CASE("External OpenGL renders to a borrowed nonzero framebuffer",
          "[gpu][external-opengl]")
{
    application app;
    gl_host host;
    gl_attachment first{host, 128, 96};
    external_opengl_device device{device_descriptor(host)};
    REQUIRE(device.valid());
    REQUIRE(device.identity() == 0xC1A0);
    REQUIRE(device.renderer_name() == "test host OpenGL");

    external_opengl_target target{device, first.descriptor(2.0f)};
    scene view{app, 64, 48};
    auto box = view.content_item->add<rectangle>();
    box->x = 8;
    box->y = 6;
    box->width = 32;
    box->height = 24;
    box->color = red;
    box->layer.enabled = true;

    REQUIRE(host.make_current());
    host.viewport(3, 4, 17, 19);
    host.scissor(5, 6, 11, 13);
    host.enable(GL_BLEND);
    host.enable(GL_SCISSOR_TEST);
    host.disable(GL_STENCIL_TEST);
    host.bind_framebuffer(GL_FRAMEBUFFER, 0);

    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(host.saves == 1);
    REQUIRE(host.restores == 1);
    REQUIRE(host.submits == 1);

    REQUIRE(host.make_current());
    GLint framebuffer{};
    std::array<GLint, 4> viewport{}, scissor{};
    host.get_integer(GL_FRAMEBUFFER_BINDING, &framebuffer);
    host.get_integer(GL_VIEWPORT, viewport.data());
    host.get_integer(GL_SCISSOR_BOX, scissor.data());
    REQUIRE(framebuffer == 0);
    REQUIRE((viewport == std::array<GLint, 4>{3, 4, 17, 19}));
    REQUIRE((scissor == std::array<GLint, 4>{5, 6, 11, 13}));
    REQUIRE(host.is_enabled(GL_BLEND));
    REQUIRE(host.is_enabled(GL_SCISSOR_TEST));
    REQUIRE_FALSE(host.is_enabled(GL_STENCIL_TEST));

    const auto pixels = target.read_pixels();
    REQUIRE(pixels);
    const auto index =
        std::size_t{30} * pixels.row_bytes + std::size_t{30} * 4;
    const auto* pixel =
        reinterpret_cast<const std::uint8_t*>(pixels.data.data() + index);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[3] > 200);

    gl_attachment second{host, 64, 48};
    target.set_framebuffer(second.descriptor());
    view.request_update();
    REQUIRE(view.render_if_needed(target, {render_background::transparent}) ==
            render_result::rendered);

    device.invalidate();
    REQUIRE_FALSE(target.available());
    view.request_update();
    REQUIRE(view.render_if_needed(target) ==
            render_result::target_unavailable);
    REQUIRE(host.alive);
}

TEST_CASE("Destroying an external OpenGL device invalidates retained targets",
          "[gpu][external-opengl]")
{
    application app;
    gl_host host;
    gl_attachment attachment{host, 64, 48};
    scene view{app, 64, 48};
    auto box = view.content_item->add<rectangle>();
    box->width = 32;
    box->height = 24;
    box->layer.enabled = true;
    std::unique_ptr<external_opengl_target> target;

    {
        external_opengl_device device{device_descriptor(host)};
        target = std::make_unique<external_opengl_target>(
            device, attachment.descriptor());
        REQUIRE(view.render(*target) == render_result::rendered);
    }

    REQUIRE_FALSE(target->available());
    view.request_update();
    REQUIRE(view.render_if_needed(*target) ==
            render_result::target_unavailable);
    target.reset();
    REQUIRE(host.alive);
}

TEST_CASE("Destroying an external OpenGL device on another thread abandons it",
          "[gpu][external-opengl]")
{
    application app;
    gl_host host;
    gl_attachment attachment{host, 64, 48};
    scene view{app, 64, 48};
    auto device =
        std::make_unique<external_opengl_device>(device_descriptor(host));
    external_opengl_target target{*device, attachment.descriptor()};
    REQUIRE(view.render(target) == render_result::rendered);

    std::thread{[&] { device.reset(); }}.join();

    REQUIRE_FALSE(target.available());
    REQUIRE(host.alive);
}
