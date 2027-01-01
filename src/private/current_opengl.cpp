#include "current_opengl.hpp"

#include "render_device.hpp"

#include <include/gpu/ganesh/gl/GrGLInterface.h>
#if defined(__ANDROID__)
#    include <EGL/egl.h>
#    include <dlfcn.h>
#    include <include/gpu/ganesh/gl/egl/GrGLMakeEGLInterface.h>
#elif defined(__linux__)
#    include <EGL/egl.h>
#    include <GL/glx.h>
#    include <include/gpu/ganesh/gl/egl/GrGLMakeEGLInterface.h>
#    include <include/gpu/ganesh/gl/glx/GrGLMakeGLXInterface.h>
#elif defined(_WIN32)
#    include <windows.h>
#    include <GL/gl.h>
#    include <include/gpu/ganesh/gl/win/GrGLMakeWinInterface.h>
#elif defined(__APPLE__)
#    include <OpenGL/OpenGL.h>
#    include <dlfcn.h>
#    include <include/gpu/ganesh/gl/mac/GrGLMakeMacInterface.h>
#endif

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>

namespace circle {

struct external_opengl_device_access
{
    static external_opengl_device make(
        external_opengl_context_descriptor descriptor,
        std::shared_ptr<gfx::render_device> device)
    {
        return external_opengl_device{descriptor, std::move(device)};
    }
};

namespace detail {
namespace {

enum class native_binding
{
    glx,
    egl,
    platform
};

struct gl_state_snapshot
{
    int draw_framebuffer{};
    int read_framebuffer{};
    std::array<int, 4> viewport{};
    std::array<int, 4> scissor_box{};
    bool scissor_test{};
    bool blend{};
    bool stencil_test{};
    int active_texture{};
    int program{};
    int vertex_array{};
    int pack_alignment{};
    int unpack_alignment{};
    int pack_row_length{};
    int unpack_row_length{};
    int pack_skip_pixels{};
    int unpack_skip_pixels{};
    int pack_skip_rows{};
    int unpack_skip_rows{};
    int blend_equation_rgb{};
    int blend_equation_alpha{};
    int blend_src_rgb{};
    int blend_dst_rgb{};
    int blend_src_alpha{};
    int blend_dst_alpha{};
    std::array<float, 4> blend_color{};
    std::array<unsigned char, 4> color_mask{};
    int stencil_front_func{};
    int stencil_front_ref{};
    int stencil_front_value_mask{};
    int stencil_front_write_mask{};
    int stencil_front_fail{};
    int stencil_front_depth_fail{};
    int stencil_front_depth_pass{};
    int stencil_back_func{};
    int stencil_back_ref{};
    int stencil_back_value_mask{};
    int stencil_back_write_mask{};
    int stencil_back_fail{};
    int stencil_back_depth_fail{};
    int stencil_back_depth_pass{};
};

struct native_context_state
{
    native_binding binding{native_binding::platform};
    void* native_context{};
    void* public_identity{};
    std::thread::id owner_thread{std::this_thread::get_id()};
    bool alive{true};
    gl_state_snapshot saved_state;
    unsigned preservation_queries{};
};

bool is_current(const native_context_state& state)
{
    if (!state.alive || state.owner_thread != std::this_thread::get_id())
        return false;
#if defined(__ANDROID__)
    return reinterpret_cast<void*>(eglGetCurrentContext()) ==
           state.native_context;
#elif defined(__linux__)
    if (state.binding == native_binding::egl)
        return reinterpret_cast<void*>(eglGetCurrentContext()) ==
               state.native_context;
    return reinterpret_cast<void*>(glXGetCurrentContext()) ==
           state.native_context;
#elif defined(_WIN32)
    return reinterpret_cast<void*>(wglGetCurrentContext()) ==
           state.native_context;
#elif defined(__APPLE__)
    return reinterpret_cast<void*>(CGLGetCurrentContext()) ==
           state.native_context;
#else
    return false;
#endif
}

opengl_proc resolve_proc(native_context_state& state, const char* name)
{
#if defined(__ANDROID__)
    if (auto proc = dlsym(RTLD_DEFAULT, name))
        return reinterpret_cast<opengl_proc>(proc);
    return reinterpret_cast<opengl_proc>(eglGetProcAddress(name));
#elif defined(__linux__)
    if (state.binding == native_binding::egl)
        return reinterpret_cast<opengl_proc>(eglGetProcAddress(name));
    return reinterpret_cast<opengl_proc>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>(name)));
#elif defined(_WIN32)
    if (auto proc = wglGetProcAddress(name))
        return reinterpret_cast<opengl_proc>(proc);
    static auto module = LoadLibraryA("opengl32.dll");
    return module ? reinterpret_cast<opengl_proc>(GetProcAddress(module, name))
                  : nullptr;
#elif defined(__APPLE__)
    return reinterpret_cast<opengl_proc>(dlsym(RTLD_DEFAULT, name));
#else
    (void)state;
    (void)name;
    return nullptr;
#endif
}

template <typename Function>
Function gl_proc(native_context_state& state, const char* name)
{
    auto result = reinterpret_cast<Function>(resolve_proc(state, name));
    if (!result)
        throw std::runtime_error(std::string{"embedded_view: missing OpenGL function "} + name);
    return result;
}

void set_capability(native_context_state& state, unsigned capability,
                    bool enabled)
{
    using toggle_fn = void (*)(unsigned);
    gl_proc<toggle_fn>(state, enabled ? "glEnable" : "glDisable")(capability);
}

void save_state_callback(void* data)
{
    auto& state = *static_cast<native_context_state*>(data);
    auto& saved = state.saved_state;
    using get_integer_fn = void (*)(unsigned, int*);
    using get_float_fn = void (*)(unsigned, float*);
    using get_boolean_fn = void (*)(unsigned, unsigned char*);
    using is_enabled_fn = unsigned char (*)(unsigned);
    const auto get_integer = gl_proc<get_integer_fn>(state, "glGetIntegerv");
    const auto get_float = gl_proc<get_float_fn>(state, "glGetFloatv");
    const auto get_boolean = gl_proc<get_boolean_fn>(state, "glGetBooleanv");
    const auto is_enabled = gl_proc<is_enabled_fn>(state, "glIsEnabled");
    state.preservation_queries = 0;
    const auto integer = [&](unsigned name, int& value) {
        get_integer(name, &value);
        ++state.preservation_queries;
    };

    integer(0x8CA6, saved.draw_framebuffer);       // DRAW_FRAMEBUFFER_BINDING
    integer(0x8CAA, saved.read_framebuffer);       // READ_FRAMEBUFFER_BINDING
    get_integer(0x0BA2, saved.viewport.data());    // VIEWPORT
    ++state.preservation_queries;
    get_integer(0x0C10, saved.scissor_box.data()); // SCISSOR_BOX
    ++state.preservation_queries;
    saved.scissor_test = is_enabled(0x0C11);       // SCISSOR_TEST
    saved.blend = is_enabled(0x0BE2);              // BLEND
    saved.stencil_test = is_enabled(0x0B90);       // STENCIL_TEST
    state.preservation_queries += 3;
    integer(0x84E0, saved.active_texture);          // ACTIVE_TEXTURE
    integer(0x8B8D, saved.program);                 // CURRENT_PROGRAM
    integer(0x85B5, saved.vertex_array);            // VERTEX_ARRAY_BINDING
    integer(0x0D05, saved.pack_alignment);          // PACK_ALIGNMENT
    integer(0x0CF5, saved.unpack_alignment);        // UNPACK_ALIGNMENT
    integer(0x0D02, saved.pack_row_length);         // PACK_ROW_LENGTH
    integer(0x0CF2, saved.unpack_row_length);       // UNPACK_ROW_LENGTH
    integer(0x0D04, saved.pack_skip_pixels);        // PACK_SKIP_PIXELS
    integer(0x0CF4, saved.unpack_skip_pixels);      // UNPACK_SKIP_PIXELS
    integer(0x0D03, saved.pack_skip_rows);          // PACK_SKIP_ROWS
    integer(0x0CF3, saved.unpack_skip_rows);        // UNPACK_SKIP_ROWS
    integer(0x8009, saved.blend_equation_rgb);      // BLEND_EQUATION_RGB
    integer(0x883D, saved.blend_equation_alpha);    // BLEND_EQUATION_ALPHA
    integer(0x80C9, saved.blend_src_rgb);           // BLEND_SRC_RGB
    integer(0x80C8, saved.blend_dst_rgb);           // BLEND_DST_RGB
    integer(0x80CB, saved.blend_src_alpha);         // BLEND_SRC_ALPHA
    integer(0x80CA, saved.blend_dst_alpha);         // BLEND_DST_ALPHA
    get_float(0x8005, saved.blend_color.data());    // BLEND_COLOR
    ++state.preservation_queries;
    get_boolean(0x0C23, saved.color_mask.data());   // COLOR_WRITEMASK
    ++state.preservation_queries;
    integer(0x0B92, saved.stencil_front_func);
    integer(0x0B97, saved.stencil_front_ref);
    integer(0x0B93, saved.stencil_front_value_mask);
    integer(0x0B98, saved.stencil_front_write_mask);
    integer(0x0B94, saved.stencil_front_fail);
    integer(0x0B95, saved.stencil_front_depth_fail);
    integer(0x0B96, saved.stencil_front_depth_pass);
    integer(0x8800, saved.stencil_back_func);
    integer(0x8CA3, saved.stencil_back_ref);
    integer(0x8CA4, saved.stencil_back_value_mask);
    integer(0x8CA5, saved.stencil_back_write_mask);
    integer(0x8801, saved.stencil_back_fail);
    integer(0x8802, saved.stencil_back_depth_fail);
    integer(0x8803, saved.stencil_back_depth_pass);
}

void restore_state_callback(void* data)
{
    auto& state = *static_cast<native_context_state*>(data);
    const auto& saved = state.saved_state;
    using bind_framebuffer_fn = void (*)(unsigned, unsigned);
    using viewport_fn = void (*)(int, int, int, int);
    using active_texture_fn = void (*)(unsigned);
    using use_program_fn = void (*)(unsigned);
    using bind_vertex_array_fn = void (*)(unsigned);
    using pixel_store_fn = void (*)(unsigned, int);
    using blend_equation_fn = void (*)(unsigned, unsigned);
    using blend_func_fn = void (*)(unsigned, unsigned, unsigned, unsigned);
    using blend_color_fn = void (*)(float, float, float, float);
    using color_mask_fn = void (*)(unsigned char, unsigned char, unsigned char,
                                   unsigned char);
    using stencil_func_fn = void (*)(unsigned, unsigned, int, unsigned);
    using stencil_mask_fn = void (*)(unsigned, unsigned);
    using stencil_op_fn = void (*)(unsigned, unsigned, unsigned, unsigned);

    gl_proc<bind_framebuffer_fn>(state, "glBindFramebuffer")(
        0x8CA9, static_cast<unsigned>(saved.draw_framebuffer)); // DRAW_FRAMEBUFFER
    gl_proc<bind_framebuffer_fn>(state, "glBindFramebuffer")(
        0x8CA8, static_cast<unsigned>(saved.read_framebuffer)); // READ_FRAMEBUFFER
    gl_proc<viewport_fn>(state, "glViewport")(
        saved.viewport[0], saved.viewport[1], saved.viewport[2], saved.viewport[3]);
    gl_proc<viewport_fn>(state, "glScissor")(
        saved.scissor_box[0], saved.scissor_box[1], saved.scissor_box[2],
        saved.scissor_box[3]);
    set_capability(state, 0x0C11, saved.scissor_test);
    set_capability(state, 0x0BE2, saved.blend);
    set_capability(state, 0x0B90, saved.stencil_test);
    gl_proc<active_texture_fn>(state, "glActiveTexture")(
        static_cast<unsigned>(saved.active_texture));
    gl_proc<use_program_fn>(state, "glUseProgram")(
        static_cast<unsigned>(saved.program));
    gl_proc<bind_vertex_array_fn>(state, "glBindVertexArray")(
        static_cast<unsigned>(saved.vertex_array));

    const auto pixel_store = gl_proc<pixel_store_fn>(state, "glPixelStorei");
    pixel_store(0x0D05, saved.pack_alignment);
    pixel_store(0x0CF5, saved.unpack_alignment);
    pixel_store(0x0D02, saved.pack_row_length);
    pixel_store(0x0CF2, saved.unpack_row_length);
    pixel_store(0x0D04, saved.pack_skip_pixels);
    pixel_store(0x0CF4, saved.unpack_skip_pixels);
    pixel_store(0x0D03, saved.pack_skip_rows);
    pixel_store(0x0CF3, saved.unpack_skip_rows);
    gl_proc<blend_equation_fn>(state, "glBlendEquationSeparate")(
        static_cast<unsigned>(saved.blend_equation_rgb),
        static_cast<unsigned>(saved.blend_equation_alpha));
    gl_proc<blend_func_fn>(state, "glBlendFuncSeparate")(
        static_cast<unsigned>(saved.blend_src_rgb),
        static_cast<unsigned>(saved.blend_dst_rgb),
        static_cast<unsigned>(saved.blend_src_alpha),
        static_cast<unsigned>(saved.blend_dst_alpha));
    gl_proc<blend_color_fn>(state, "glBlendColor")(
        saved.blend_color[0], saved.blend_color[1], saved.blend_color[2],
        saved.blend_color[3]);
    gl_proc<color_mask_fn>(state, "glColorMask")(
        saved.color_mask[0], saved.color_mask[1], saved.color_mask[2],
        saved.color_mask[3]);
    const auto stencil_func =
        gl_proc<stencil_func_fn>(state, "glStencilFuncSeparate");
    const auto stencil_mask =
        gl_proc<stencil_mask_fn>(state, "glStencilMaskSeparate");
    const auto stencil_op =
        gl_proc<stencil_op_fn>(state, "glStencilOpSeparate");
    stencil_func(0x0404, static_cast<unsigned>(saved.stencil_front_func),
                 saved.stencil_front_ref,
                 static_cast<unsigned>(saved.stencil_front_value_mask));
    stencil_mask(0x0404, static_cast<unsigned>(saved.stencil_front_write_mask));
    stencil_op(0x0404, static_cast<unsigned>(saved.stencil_front_fail),
               static_cast<unsigned>(saved.stencil_front_depth_fail),
               static_cast<unsigned>(saved.stencil_front_depth_pass));
    stencil_func(0x0405, static_cast<unsigned>(saved.stencil_back_func),
                 saved.stencil_back_ref,
                 static_cast<unsigned>(saved.stencil_back_value_mask));
    stencil_mask(0x0405, static_cast<unsigned>(saved.stencil_back_write_mask));
    stencil_op(0x0405, static_cast<unsigned>(saved.stencil_back_fail),
               static_cast<unsigned>(saved.stencil_back_depth_fail),
               static_cast<unsigned>(saved.stencil_back_depth_pass));
}

bool make_current_callback(void* data)
{
    return is_current(*static_cast<native_context_state*>(data));
}

opengl_proc get_proc_callback(void* data, const char* name)
{
    return resolve_proc(*static_cast<native_context_state*>(data), name);
}

bool valid_callback(void* data)
{
    const auto& state = *static_cast<native_context_state*>(data);
    return state.alive && state.owner_thread == std::this_thread::get_id();
}

void submit_callback(void* data)
{
    auto& state = *static_cast<native_context_state*>(data);
    using flush_fn = void (*)();
    if (auto flush = reinterpret_cast<flush_fn>(resolve_proc(state, "glFlush")))
        flush();
}

struct discovered_context
{
    std::shared_ptr<native_context_state> state;
    sk_sp<const GrGLInterface> gl_interface;
    external_opengl_api api{external_opengl_api::desktop};
};

discovered_context discover_context(void* public_identity)
{
    if (!public_identity)
        throw std::invalid_argument(
            "embedded_view: context identity cannot be null");

    discovered_context result;
    result.state = std::make_shared<native_context_state>();
    result.state->public_identity = public_identity;
#if defined(__ANDROID__)
    if (const auto current = eglGetCurrentContext(); current != EGL_NO_CONTEXT)
    {
        result.state->binding = native_binding::egl;
        result.state->native_context = reinterpret_cast<void*>(current);
        result.gl_interface = GrGLInterfaces::MakeEGL();
    }
    else
    {
        throw std::runtime_error("embedded_view: no current EGL context");
    }
#elif defined(__linux__)
    if (const auto current = eglGetCurrentContext(); current != EGL_NO_CONTEXT)
    {
        result.state->binding = native_binding::egl;
        result.state->native_context = reinterpret_cast<void*>(current);
        result.gl_interface = GrGLInterfaces::MakeEGL();
    }
    else if (const auto current = glXGetCurrentContext())
    {
        result.state->binding = native_binding::glx;
        result.state->native_context = reinterpret_cast<void*>(current);
        result.gl_interface = GrGLInterfaces::MakeGLX();
    }
    else
    {
        throw std::runtime_error(
            "embedded_view: no current EGL or GLX context");
    }
#elif defined(_WIN32)
    result.state->native_context = reinterpret_cast<void*>(wglGetCurrentContext());
    result.gl_interface = GrGLInterfaces::MakeWin();
#elif defined(__APPLE__)
    result.state->native_context = reinterpret_cast<void*>(CGLGetCurrentContext());
    result.gl_interface = GrGLInterfaces::MakeMac();
#else
    throw std::runtime_error(
        "embedded_view: current-context OpenGL is unsupported on this platform");
#endif
    if (!result.state->native_context || !result.gl_interface)
        throw std::runtime_error(
            "embedded_view: cannot create the native Skia GL interface");

    using get_string_fn = const unsigned char* (*)(unsigned);
    auto get_string = reinterpret_cast<get_string_fn>(
        resolve_proc(*result.state, "glGetString"));
    constexpr unsigned gl_version = 0x1F02;
    const auto* version = get_string ? get_string(gl_version) : nullptr;
    if (!version)
        throw std::runtime_error(
            "embedded_view: current OpenGL context has no version string");
    const std::string_view version_text{
        reinterpret_cast<const char*>(version)};
    if (version_text.find("OpenGL ES") != std::string_view::npos)
        result.api = external_opengl_api::es;
    return result;
}

struct context_key
{
    std::thread::id thread;
    void* identity{};

    bool operator==(const context_key& other) const noexcept
    {
        return thread == other.thread && identity == other.identity;
    }
};

struct context_key_hash
{
    std::size_t operator()(const context_key& value) const noexcept
    {
        auto first = std::hash<std::thread::id>{}(value.thread);
        auto second = std::hash<void*>{}(value.identity);
        return first ^ (second + 0x9e3779b9u + (first << 6) + (first >> 2));
    }
};

struct context_entry
{
    context_entry() = default;
    context_entry(const context_entry&) = delete;
    context_entry& operator=(const context_entry&) = delete;
    // Cached textures can keep the device alive for longer, but its callbacks
    // use the state, so the device must stop calling them.
    ~context_entry()
    {
        if (device)
            device->shutdown();
    }

    std::shared_ptr<native_context_state> state;
    external_opengl_api api{external_opengl_api::desktop};
    std::shared_ptr<gfx::render_device> device;
};

std::mutex registry_mutex;
std::unordered_map<context_key, std::weak_ptr<context_entry>, context_key_hash>
    registry;

external_opengl_context_descriptor descriptor_for(
    native_context_state& state, current_gl_state_policy policy)
{
    external_opengl_context_descriptor descriptor;
    descriptor.user_data = &state;
    descriptor.make_current = &make_current_callback;
    descriptor.get_proc_address = &get_proc_callback;
    descriptor.is_valid = &valid_callback;
    descriptor.submit = &submit_callback;
    descriptor.api = external_opengl_api::desktop;
    descriptor.identity =
        static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(
            state.public_identity));
    if (policy == current_gl_state_policy::preserve)
    {
        descriptor.save_state = &save_state_callback;
        descriptor.restore_state = &restore_state_callback;
    }
    return descriptor;
}

std::shared_ptr<context_entry> acquire_entry(void* public_identity)
{
    auto discovered = discover_context(public_identity);
    const context_key key{std::this_thread::get_id(), public_identity};
    std::lock_guard<std::mutex> lock{registry_mutex};
    if (auto existing = registry[key].lock())
    {
        if (existing->state->native_context ==
                discovered.state->native_context &&
            existing->state->binding == discovered.state->binding &&
            existing->device->valid())
            return existing;
        // The host replaced the context. A later one can get the address of
        // the old one, which must not make the old one look current again.
        existing->state->alive = false;
    }

    auto entry = std::make_shared<context_entry>();
    entry->state = std::move(discovered.state);
    entry->api = discovered.api;
    auto descriptor =
        descriptor_for(*entry->state, current_gl_state_policy::host_resets);
    descriptor.api = discovered.api;
    entry->device = gfx::render_device::adopt(
        descriptor, std::move(discovered.gl_interface));
    registry[key] = entry;
    return entry;
}

} // namespace

struct current_opengl_session::impl
{
    impl(void* identity, current_gl_state_policy value)
        : policy{value}, entry{acquire_entry(identity)},
          wrapper{make_wrapper()}
    {
    }

    external_opengl_device make_wrapper()
    {
        auto descriptor = descriptor_for(*entry->state, policy);
        descriptor.api = entry->api;
        return external_opengl_device_access::make(descriptor, entry->device);
    }

    current_gl_state_policy policy;
    std::shared_ptr<context_entry> entry;
    external_opengl_device wrapper;
};

current_opengl_session::current_opengl_session(
    void* context_identity, current_gl_state_policy policy)
    : impl_{std::make_unique<impl>(context_identity, policy)}
{
}

current_opengl_session::~current_opengl_session() = default;

external_opengl_device& current_opengl_session::device()
{
    return impl_->wrapper;
}

external_opengl_framebuffer current_opengl_session::framebuffer(
    int logical_width, int logical_height, float device_pixel_ratio) const
{
    if (!current())
        throw std::runtime_error(
            "embedded_view: initialized OpenGL context is not current");
    if (logical_width <= 0 || logical_height <= 0)
        throw std::runtime_error("embedded_view: logical size is empty");

    auto& state = *impl_->entry->state;
    using get_integer_fn = void (*)(unsigned, int*);
    auto get_integer = reinterpret_cast<get_integer_fn>(
        resolve_proc(state, "glGetIntegerv"));
    if (!get_integer)
        throw std::runtime_error("embedded_view: glGetIntegerv is unavailable");

    constexpr unsigned gl_framebuffer_binding = 0x8CA6;
    constexpr unsigned gl_viewport = 0x0BA2;
    constexpr unsigned gl_samples = 0x80A9;
    constexpr unsigned gl_stencil_bits = 0x0D57;
    int framebuffer{};
    std::array<int, 4> viewport{};
    int samples{};
    int stencil_bits{};
    get_integer(gl_framebuffer_binding, &framebuffer);
    get_integer(gl_viewport, viewport.data());
    get_integer(gl_samples, &samples);
    get_integer(gl_stencil_bits, &stencil_bits);
    if (viewport[0] != 0 || viewport[1] != 0)
        throw std::runtime_error(
            "embedded_view: offset OpenGL viewports are unsupported");

    const auto expected_width =
        static_cast<int>(std::ceil(logical_width * device_pixel_ratio));
    const auto expected_height =
        static_cast<int>(std::ceil(logical_height * device_pixel_ratio));
    if (viewport[2] != expected_width || viewport[3] != expected_height)
        throw std::runtime_error(
            "embedded_view: viewport size does not match logical size and DPR");

    external_opengl_framebuffer result;
    result.framebuffer = static_cast<std::uint32_t>(framebuffer);
    result.pixel_width = static_cast<std::uint32_t>(viewport[2]);
    result.pixel_height = static_cast<std::uint32_t>(viewport[3]);
    result.device_pixel_ratio = device_pixel_ratio;
    result.sample_count = static_cast<std::uint32_t>(std::max(0, samples));
    result.stencil_bits =
        static_cast<std::uint32_t>(std::max(0, stencil_bits));
    return result;
}

bool current_opengl_session::current() const
{
    return is_current(*impl_->entry->state);
}

const void* current_opengl_session::shared_device_identity() const
{
    return impl_->entry->device.get();
}

unsigned current_opengl_session::preservation_query_count() const
{
    return impl_->entry->state->preservation_queries;
}

void current_opengl_session::abandon() noexcept
{
    impl_->entry->state->alive = false;
    try
    {
        impl_->wrapper.invalidate();
    }
    catch (...)
    {
    }
}

} // namespace detail
} // namespace circle
