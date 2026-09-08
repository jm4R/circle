#pragma once

#include <circle/utils/gfx.hpp>
#include <include/core/SkSurface.h>
#include <memory>
#include <string>

namespace circle::gfx {

// One Ganesh context per GL context, shared by compatible SDL windows.
class render_device
{
public:
    static std::shared_ptr<render_device> acquire();
    static void shutdown_all();
    ~render_device();
    bool activate(SDL_Window* window = nullptr);
    bool valid() const;
    void shutdown();
    void reset_state();
    void submit(bool wait = false);
    void set_vsync(bool enabled);
    sk_sp<SkSurface> target(int width, int height);
    sk_sp<SkSurface> framebuffer(int width, int height);
    GrDirectContext* ganesh() const;
    const std::string& name() const;
    bool hardware() const;
    std::uint64_t allocations() const;

private:
    render_device();
    struct impl;
    std::unique_ptr<impl> impl_;
};

// Never silently falls back to CPU when a GPU context was requested.
sk_sp<SkSurface> make_surface(const context& ctx, int width, int height);

} // namespace circle::gfx
