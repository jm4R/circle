#include "render_device.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <include/core/SkColorSpace.h>
#include <include/gpu/ganesh/GrBackendSurface.h>
#include <include/gpu/ganesh/GrDirectContext.h>
#include <include/gpu/ganesh/SkSurfaceGanesh.h>
#include <include/gpu/ganesh/gl/GrGLAssembleInterface.h>
#include <include/gpu/ganesh/gl/GrGLBackendSurface.h>
#include <include/gpu/ganesh/gl/GrGLDirectContext.h>
#include <include/gpu/ganesh/gl/GrGLInterface.h>
#include <include/gpu/ganesh/gl/GrGLTypes.h>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace circle::gfx {
namespace {
std::weak_ptr<render_device> shared_device;
std::vector<std::weak_ptr<render_device>> devices;
} // namespace

struct render_device::impl
{
    SDL_Window* anchor{};
    SDL_GLContext gl{};
    sk_sp<const GrGLInterface> interface;
    sk_sp<GrDirectContext> context;
    std::string name;
    bool hardware{};
    std::uint64_t allocations{};
    ~impl()
    {
        const bool current = gl && anchor && SDL_GL_MakeCurrent(anchor, gl);
        if (context)
        {
            if (current)
            {
                context->releaseResourcesAndAbandonContext();
            }
            else
            {
                context->abandonContext();
            }
            context.reset();
        }
        if (gl)
        {
            SDL_GL_DestroyContext(gl);
        }
        if (anchor)
        {
            SDL_DestroyWindow(anchor);
        }
    }
};

render_device::render_device() : impl_(std::make_unique<impl>())
{
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
#ifdef __APPLE__
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    impl_->anchor = SDL_CreateWindow("Circle GPU resources", 1, 1,
                                     SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!impl_->anchor || !(impl_->gl = SDL_GL_CreateContext(impl_->anchor)))
    {
        throw std::runtime_error(std::string("OpenGL initialization: ") +
                                 SDL_GetError());
    }
    impl_->interface =
        GrGLMakeAssembledGLInterface(nullptr, [](void*, const char* name) {
            // SDL resolves GL functions, not EGL entry points. Some GLX drivers
            // return non-null dispatch stubs even for unknown egl* names.
            if (std::string_view(name).substr(0, 2) != "gl")
            {
                return static_cast<GrGLFuncPtr>(nullptr);
            }
            return reinterpret_cast<GrGLFuncPtr>(SDL_GL_GetProcAddress(name));
        });
    if (!impl_->interface ||
        !(impl_->context = GrDirectContexts::MakeGL(impl_->interface)))
    {
        throw std::runtime_error("Skia Ganesh OpenGL initialization failed");
    }
    impl_->context->setResourceCacheLimit(128 * 1024 * 1024);
    const auto get_string = reinterpret_cast<GrGLGetStringFn*>(
        SDL_GL_GetProcAddress("glGetString"));
    const auto* name = get_string ? get_string(0x1F01) : nullptr; // GL_RENDERER
    impl_->name =
        name ? reinterpret_cast<const char*>(name) : "unknown OpenGL renderer";
    auto lower = impl_->name;
    std::transform(
        lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    impl_->hardware = name && lower.find("llvmpipe") == std::string::npos &&
                      lower.find("softpipe") == std::string::npos &&
                      lower.find("swrast") == std::string::npos &&
                      lower.find("software") == std::string::npos &&
                      lower.find("swiftshader") == std::string::npos;
}

render_device::~render_device() = default;

std::shared_ptr<render_device> render_device::acquire()
{
    if (auto device = shared_device.lock(); device && device->valid())
    {
        return device;
    }
    auto device = std::shared_ptr<render_device>(new render_device);
    shared_device = device;
    devices.erase(
        std::remove_if(devices.begin(), devices.end(),
                       [](const auto& entry) { return entry.expired(); }),
        devices.end());
    devices.push_back(device);
    return device;
}

void render_device::shutdown_all()
{
    for (auto& entry : devices)
    {
        if (auto device = entry.lock())
        {
            device->shutdown();
        }
    }
    devices.clear();
    shared_device.reset();
}

bool render_device::valid() const
{
    return impl_->context && !impl_->context->abandoned();
}

bool render_device::activate(SDL_Window* window)
{
    if (!valid())
    {
        return false;
    }
    if (SDL_GL_GetCurrentContext() == impl_->gl)
    {
        if (!window || SDL_GL_GetCurrentWindow() == window)
        {
            return true;
        }
        // Submit default-framebuffer work to its original drawable.
        impl_->context->flushAndSubmit();
    }
    if (!SDL_GL_MakeCurrent(window ? window : impl_->anchor, impl_->gl))
    {
        impl_->context->abandonContext();
        return false;
    }
    return true;
}

void render_device::shutdown()
{
    if (!impl_->gl)
    {
        return;
    }
    if (SDL_GL_MakeCurrent(impl_->anchor, impl_->gl))
    {
        impl_->context->releaseResourcesAndAbandonContext();
    }
    else
    {
        impl_->context->abandonContext();
    }
    impl_->context.reset();
    SDL_GL_DestroyContext(std::exchange(impl_->gl, nullptr));
    SDL_DestroyWindow(std::exchange(impl_->anchor, nullptr));
}

void render_device::reset_state()
{
    impl_->context->resetContext();
}
void render_device::submit(bool wait)
{
    if (activate())
    {
        impl_->context->flushAndSubmit(wait ? GrSyncCpu::kYes : GrSyncCpu::kNo);
    }
}
void render_device::set_vsync(bool enabled)
{
    SDL_GL_SetSwapInterval(enabled ? 1 : 0);
}
GrDirectContext* render_device::ganesh() const
{
    return impl_->context.get();
}
const std::string& render_device::name() const
{
    return impl_->name;
}
bool render_device::hardware() const
{
    return impl_->hardware;
}
std::uint64_t render_device::allocations() const
{
    return impl_->allocations;
}

sk_sp<SkSurface> render_device::target(int w, int h)
{
    if (!activate())
    {
        return nullptr;
    }
    auto surface =
        SkSurfaces::RenderTarget(impl_->context.get(), skgpu::Budgeted::kYes,
                                 SkImageInfo::MakeN32Premul(w, h));
    if (surface)
    {
        ++impl_->allocations;
    }
    return surface;
}

sk_sp<SkSurface> render_device::framebuffer(int w, int h)
{
    GrGLFramebufferInfo info{0, 0x8058}; // Default framebuffer, GL_RGBA8.
    int stencil{};
    SDL_GL_GetAttribute(SDL_GL_STENCIL_SIZE, &stencil);
    auto target = GrBackendRenderTargets::MakeGL(w, h, 0, stencil, info);
    return SkSurfaces::WrapBackendRenderTarget(
        impl_->context.get(), target, kBottomLeft_GrSurfaceOrigin,
        kRGBA_8888_SkColorType, nullptr, nullptr);
}

sk_sp<SkSurface> make_surface(const context& ctx, int w, int h)
{
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384 ||
        static_cast<std::uint64_t>(w) * h > 16777216)
    {
        return nullptr;
    }
    return ctx.device ? ctx.device->target(w, h)
                      : SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
}

} // namespace circle::gfx
