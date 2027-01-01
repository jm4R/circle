#pragma once

#include <circle/utils/gfx.hpp>
#include <private/context_access.hpp>
#include <include/core/SkSurface.h>
#include <memory>
#include <string>
class GrDirectContext;
struct GrGLInterface;
struct SDL_Window;

namespace circle {
struct external_opengl_context_descriptor;
enum class external_opengl_origin;
}

namespace circle::gfx {

// One Ganesh context per GL context, shared by compatible SDL windows.
// A WebGL context belongs to a single canvas, so on Emscripten the device is
// created on (and limited to) the window passed to acquire().
class render_device
{
public:
    static std::shared_ptr<render_device>
        adopt(const external_opengl_context_descriptor& descriptor);
    static std::shared_ptr<render_device>
        adopt(const external_opengl_context_descriptor& descriptor,
              sk_sp<const GrGLInterface> interface);
    static std::shared_ptr<render_device> acquire(SDL_Window* window = nullptr);
    static void shutdown_all();
    ~render_device();
    bool activate(SDL_Window* window = nullptr);
    bool valid() const;
    void shutdown();
    void reset_state();
    void submit(bool wait = false);
    void set_vsync(bool enabled);
    sk_sp<SkSurface> framebuffer(std::uint32_t id, int width, int height,
                                 int samples, int stencil_bits,
                                 external_opengl_origin origin);
    sk_sp<SkSurface> target(int width, int height);
    sk_sp<SkSurface> framebuffer(int width, int height);
    GrDirectContext* ganesh() const;
    const std::string& name() const;
    bool hardware() const;
    std::uint64_t allocations() const;

private:
    explicit render_device(SDL_Window* window);
    render_device(const external_opengl_context_descriptor& descriptor,
                  sk_sp<const GrGLInterface> interface);
    explicit render_device(const external_opengl_context_descriptor& descriptor);
    struct impl;
    std::unique_ptr<impl> impl_;
};

// Never silently falls back to CPU when a GPU context was requested.
sk_sp<SkSurface> make_surface(const context& ctx, int width, int height);

} // namespace circle::gfx
