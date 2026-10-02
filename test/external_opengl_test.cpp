#include <catch2/catch.hpp>

#include <circle/application.hpp>
#include <circle/embedded_view.hpp>
#include <circle/opengl.hpp>
#include <circle/rectangle.hpp>
#include <circle/scene.hpp>
#include "embedded_view_test_access.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#if defined(__linux__)
#    include <EGL/egl.h>
#    include <GL/glx.h>
#    include <include/gpu/ganesh/gl/egl/GrGLMakeEGLInterface.h>
#    include <include/gpu/ganesh/gl/glx/GrGLMakeGLXInterface.h>
#elif defined(_WIN32)
#    include <include/gpu/ganesh/gl/win/GrGLMakeWinInterface.h>
#elif defined(__APPLE__)
#    include <include/gpu/ganesh/gl/mac/GrGLMakeMacInterface.h>
#endif
#include <include/gpu/ganesh/gl/GrGLInterface.h>


#include <array>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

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
using PFNGLGETFLOATVPROC = void(APIENTRY*)(GLenum, GLfloat*);
using PFNGLACTIVETEXTUREPROC = void(APIENTRY*)(GLenum);
using PFNGLPIXELSTOREIPROC = void(APIENTRY*)(GLenum, GLint);
using PFNGLBLENDEQUATIONSEPARATEPROC = void(APIENTRY*)(GLenum, GLenum);
using PFNGLBLENDFUNCSEPARATEPROC =
    void(APIENTRY*)(GLenum, GLenum, GLenum, GLenum);
using PFNGLBLENDCOLORPROC = void(APIENTRY*)(GLfloat, GLfloat, GLfloat, GLfloat);
using PFNGLCOLORMASKPROC =
    void(APIENTRY*)(GLboolean, GLboolean, GLboolean, GLboolean);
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

struct observed_gl_state
{
    std::vector<GLint> integers;
    std::array<GLfloat, 4> blend_color{};
};

observed_gl_state observe_gl_state(gl_host& host)
{
    observed_gl_state result;
    const std::array<GLenum, 33> scalar_names{
        GL_DRAW_FRAMEBUFFER_BINDING, GL_READ_FRAMEBUFFER_BINDING, GL_ACTIVE_TEXTURE,
        GL_CURRENT_PROGRAM, GL_VERTEX_ARRAY_BINDING, GL_PACK_ALIGNMENT,
        GL_UNPACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_UNPACK_ROW_LENGTH,
        GL_PACK_SKIP_PIXELS, GL_UNPACK_SKIP_PIXELS, GL_PACK_SKIP_ROWS,
        GL_UNPACK_SKIP_ROWS, GL_BLEND_EQUATION_RGB, GL_BLEND_EQUATION_ALPHA,
        GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB, GL_BLEND_SRC_ALPHA, GL_BLEND_DST_ALPHA,
        GL_STENCIL_FUNC, GL_STENCIL_REF, GL_STENCIL_VALUE_MASK, GL_STENCIL_WRITEMASK,
        GL_STENCIL_FAIL, GL_STENCIL_PASS_DEPTH_FAIL, GL_STENCIL_PASS_DEPTH_PASS,
        GL_STENCIL_BACK_FUNC, GL_STENCIL_BACK_REF, GL_STENCIL_BACK_VALUE_MASK,
        GL_STENCIL_BACK_WRITEMASK, GL_STENCIL_BACK_FAIL,
        GL_STENCIL_BACK_PASS_DEPTH_FAIL, GL_STENCIL_BACK_PASS_DEPTH_PASS};
    for (const auto name : scalar_names)
    {
        GLint value{};
        host.get_integer(name, &value);
        result.integers.push_back(value);
    }
    for (const auto name : {GL_VIEWPORT, GL_SCISSOR_BOX, GL_COLOR_WRITEMASK})
    {
        std::array<GLint, 4> values{};
        host.get_integer(name, values.data());
        result.integers.insert(result.integers.end(), values.begin(), values.end());
    }
    result.integers.push_back(host.is_enabled(GL_SCISSOR_TEST));
    result.integers.push_back(host.is_enabled(GL_BLEND));
    result.integers.push_back(host.is_enabled(GL_STENCIL_TEST));
    load_gl<PFNGLGETFLOATVPROC>("glGetFloatv")(GL_BLEND_COLOR, result.blend_color.data());
    return result;
}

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

enum class native_gl_binding
{
    platform,
    glx,
    egl
};

std::pair<native_gl_binding, sk_sp<const GrGLInterface>>
current_native_interface()
{
#if defined(__linux__)
    if (eglGetCurrentContext() != EGL_NO_CONTEXT)
        return {native_gl_binding::egl, GrGLInterfaces::MakeEGL()};
    if (glXGetCurrentContext())
        return {native_gl_binding::glx, GrGLInterfaces::MakeGLX()};
    throw std::runtime_error("No current EGL or GLX context");
#elif defined(_WIN32)
    return {native_gl_binding::platform, GrGLInterfaces::MakeWin()};
#elif defined(__APPLE__)
    return {native_gl_binding::platform, GrGLInterfaces::MakeMac()};
#else
    throw std::runtime_error("Unsupported native OpenGL platform");
#endif
}

external_opengl_framebuffer current_framebuffer(gl_host& host, float dpr = 1)
{
    GLint framebuffer{};
    std::array<GLint, 4> viewport{};
    GLint samples{};
    GLint stencil_bits{};
    host.get_integer(GL_FRAMEBUFFER_BINDING, &framebuffer);
    host.get_integer(GL_VIEWPORT, viewport.data());
    host.get_integer(GL_SAMPLES, &samples);
    host.get_integer(GL_STENCIL_BITS, &stencil_bits);
    if (viewport[0] != 0 || viewport[1] != 0)
        throw std::runtime_error(
            "Current-context prototype does not support offset viewports");
    if (viewport[2] <= 0 || viewport[3] <= 0)
        throw std::runtime_error("Current OpenGL viewport is empty");

    external_opengl_framebuffer result;
    result.framebuffer = static_cast<std::uint32_t>(framebuffer);
    result.pixel_width = static_cast<std::uint32_t>(viewport[2]);
    result.pixel_height = static_cast<std::uint32_t>(viewport[3]);
    result.device_pixel_ratio = dpr;
    result.sample_count = static_cast<std::uint32_t>(std::max(0, samples));
    result.stencil_bits =
        static_cast<std::uint32_t>(std::max(0, stencil_bits));
    return result;
}

} // namespace

TEST_CASE("Current-context prototype reuses the external OpenGL path",
          "[gpu][external-opengl][current-context]")
{
    application app;
    gl_host host;
    const auto [binding, interface] = current_native_interface();
    REQUIRE(interface);
#if defined(__linux__)
    REQUIRE((binding == native_gl_binding::glx ||
             binding == native_gl_binding::egl));
#else
    REQUIRE(binding == native_gl_binding::platform);
#endif

    gl_attachment attachment{host, 128, 96};
    host.bind_framebuffer(GL_FRAMEBUFFER, attachment.framebuffer);
    host.viewport(0, 0, attachment.width, attachment.height);
    auto framebuffer = current_framebuffer(host, 2);
    REQUIRE(framebuffer.framebuffer == attachment.framebuffer);
    REQUIRE(framebuffer.pixel_width == 128);
    REQUIRE(framebuffer.pixel_height == 96);

    external_opengl_device device{device_descriptor(host)};
    external_opengl_target target{device, framebuffer};
    scene first{app, 64, 48};
    scene second{app, 64, 48};
    auto first_box = first.content_item->add<rectangle>();
    first_box->width = 64;
    first_box->height = 48;
    first_box->color = red;
    auto second_box = second.content_item->add<rectangle>();
    second_box->width = 64;
    second_box->height = 48;
    second_box->color = blue;

    REQUIRE(first.render(target, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(second.render(target, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(first.render(target, {render_background::transparent}) ==
            render_result::rendered);

    host.viewport(1, 0, attachment.width - 1, attachment.height);
    REQUIRE_THROWS_WITH(
        current_framebuffer(host, 2),
        "Current-context prototype does not support offset viewports");


    host.bind_framebuffer(GL_FRAMEBUFFER, 0);
    host.viewport(0, 0, 64, 48);
    const auto default_framebuffer = current_framebuffer(host);
    REQUIRE(default_framebuffer.framebuffer == 0);
    REQUIRE(default_framebuffer.pixel_width == 64);
    REQUIRE(default_framebuffer.pixel_height == 48);

    REQUIRE(SDL_GL_MakeCurrent(host.window, nullptr));
    host.alive = false;
    device.invalidate();
    host.alive = true;
    REQUIRE_FALSE(device.valid());
}

TEST_CASE("Current-context prototype supports host-resets state policy",
          "[gpu][external-opengl][current-context]")
{
    application app;
    gl_host host;
    gl_attachment attachment{host, 64, 48};
    host.bind_framebuffer(GL_FRAMEBUFFER, attachment.framebuffer);
    host.viewport(0, 0, attachment.width, attachment.height);

    auto descriptor = device_descriptor(host);
    descriptor.save_state = nullptr;
    descriptor.restore_state = nullptr;
    external_opengl_device device{descriptor};
    external_opengl_target target{device, current_framebuffer(host)};
    scene view{app, 64, 48};
    auto box = view.content_item->add<rectangle>();
    box->width = 64;
    box->height = 48;
    box->color = green;

    REQUIRE(view.render(target, {render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(host.saves == 0);
    REQUIRE(host.restores == 0);
    REQUIRE(host.submits == 1);
}


TEST_CASE("Embedded views share a current OpenGL context and follow its FBO",
          "[gpu][external-opengl][embedded-view]")
{
    gl_host host;
    gl_attachment first_attachment{host, 128, 96};
    gl_attachment second_attachment{host, 64, 48};
    embedded_view first;
    embedded_view second{{embedded_gl_state_policy::host_resets}};

    REQUIRE(host.make_current());
    first.initialize_opengl(host.context);
    second.initialize_opengl(host.context);
    REQUIRE(embedded_view_test_access::opengl_device_identity(first));
    REQUIRE(embedded_view_test_access::opengl_device_identity(first) ==
            embedded_view_test_access::opengl_device_identity(second));
    first.set_size(64, 48, 2);
    second.set_size(64, 48);
    auto first_box = first.make_content<rectangle>();
    first_box->width = 64;
    first_box->height = 48;
    first_box->color = red;
    first_box->layer.enabled = true;
    auto second_box = second.make_content<rectangle>();
    second_box->width = 64;
    second_box->height = 48;
    second_box->color = blue;

    host.bind_framebuffer(GL_FRAMEBUFFER, first_attachment.framebuffer);
    host.viewport(0, 0, 128, 96);
    host.scissor(7, 9, 31, 27);
    host.enable(GL_SCISSOR_TEST);
    host.enable(GL_BLEND);
    host.disable(GL_STENCIL_TEST);
    load_gl<PFNGLACTIVETEXTUREPROC>("glActiveTexture")(GL_TEXTURE3);
    const auto pixel_store = load_gl<PFNGLPIXELSTOREIPROC>("glPixelStorei");
    pixel_store(GL_PACK_ALIGNMENT, 2);
    pixel_store(GL_UNPACK_ALIGNMENT, 2);
    pixel_store(GL_PACK_ROW_LENGTH, 17);
    pixel_store(GL_UNPACK_ROW_LENGTH, 19);
    pixel_store(GL_PACK_SKIP_PIXELS, 2);
    pixel_store(GL_UNPACK_SKIP_PIXELS, 3);
    pixel_store(GL_PACK_SKIP_ROWS, 4);
    pixel_store(GL_UNPACK_SKIP_ROWS, 5);
    load_gl<PFNGLBLENDEQUATIONSEPARATEPROC>("glBlendEquationSeparate")(
        GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
    load_gl<PFNGLBLENDFUNCSEPARATEPROC>("glBlendFuncSeparate")(
        GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ZERO);
    load_gl<PFNGLBLENDCOLORPROC>("glBlendColor")(0.125f, 0.25f, 0.5f,
                                                  0.75f);
    load_gl<PFNGLCOLORMASKPROC>("glColorMask")(GL_TRUE, GL_FALSE, GL_TRUE,
                                                GL_FALSE);
    const auto state_before = observe_gl_state(host);
    REQUIRE(first.render({render_background::transparent}) ==
            render_result::rendered);
    const auto state_after = observe_gl_state(host);
    REQUIRE(state_after.integers == state_before.integers);
    REQUIRE(state_after.blend_color == state_before.blend_color);
    REQUIRE(embedded_view_test_access::preservation_queries(first) >= 30);

    host.bind_framebuffer(GL_FRAMEBUFFER, second_attachment.framebuffer);
    host.viewport(0, 0, 64, 48);
    const auto preserve_queries =
        embedded_view_test_access::preservation_queries(second);
    REQUIRE(second.render({render_background::transparent}) ==
            render_result::rendered);
    REQUIRE(embedded_view_test_access::preservation_queries(second) ==
            preserve_queries);


    first.set_size(32, 24, 2);
    host.bind_framebuffer(GL_FRAMEBUFFER, second_attachment.framebuffer);
    host.viewport(0, 0, 64, 48);
    REQUIRE(first.render({render_background::transparent}) ==
            render_result::rendered);
    first.set_size(64, 48, 2);

    host.bind_framebuffer(GL_FRAMEBUFFER, 0);
    host.viewport(0, 0, 64, 48);
    REQUIRE(second.render({render_background::transparent}) ==
            render_result::rendered);

    REQUIRE_THROWS_WITH(first.render(),
                        "embedded_view: viewport size does not match logical size and DPR");
    first.abandon_context();
    REQUIRE(first.render() == render_result::target_unavailable);
}
TEST_CASE("Embedded view replaces a native context under a stable host identity",
          "[gpu][external-opengl][embedded-view]")
{
    int stable_identity;
    embedded_view view;
    view.set_size(64, 48);
    {
        gl_host first_host;
        REQUIRE(first_host.make_current());
        view.initialize_opengl(&stable_identity);
        first_host.bind_framebuffer(GL_FRAMEBUFFER, 0);
        first_host.viewport(0, 0, 64, 48);
        REQUIRE(view.render() == render_result::rendered);
    }
    {
        gl_host replacement_host;
        REQUIRE(replacement_host.make_current());
        view.initialize_opengl(&stable_identity);
        replacement_host.bind_framebuffer(GL_FRAMEBUFFER, 0);
        replacement_host.viewport(0, 0, 64, 48);
        REQUIRE(view.render() == render_result::rendered);
    }
}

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
