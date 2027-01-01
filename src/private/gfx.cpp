#include "gfx.hpp"
#include "render_device.hpp"

#include <circle/diagnostics.hpp>

#include <SDL3/SDL.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkSurface.h>

#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace circle::gfx {

namespace {
constexpr auto native_pixel_format = kN32_SkColorType == kBGRA_8888_SkColorType
                                         ? SDL_PIXELFORMAT_BGRA32
                                         : SDL_PIXELFORMAT_RGBA32;

void release_surface(window_context& ctx)
{
    if (device_of(ctx))
    {
        device_of(ctx)->activate();
    }
    if (ctx.surface)
    {
        ctx.surface->unref();
    }
    ctx.surface = nullptr;
    ctx.canvas = nullptr;
}
} // namespace

void init_engine(bool initialize_sdl)
{
    if (initialize_sdl && !SDL_Init(SDL_INIT_VIDEO))
    {
        throw std::runtime_error(std::string{"Could not init SDL: "} +
                                 SDL_GetError());
    }
    if (initialize_sdl)
    {
        // application decides itself, because a window may reject closing.
        SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
        SDL_SetHint(SDL_HINT_MAC_CTRL_CLICK_EMULATE_RIGHT_CLICK, "1");
    }
}

void destroy_engine(bool quit_sdl) noexcept
{
    render_device::shutdown_all();
    if (quit_sdl)
    {
        SDL_Quit();
    }
}

void event_wait(event& ev)
{
    SDL_WaitEvent(&ev);
}

bool event_wait_timeout(event& ev, int timeout_ms)
{
    return SDL_WaitEventTimeout(&ev, timeout_ms);
}

bool event_poll(event& ev)
{
    return SDL_PollEvent(&ev);
}

bool event_push(event ev)
{
    return SDL_PushEvent(&ev);
}

std::vector<std::uint32_t> window_ids()
{
    int count{};
    auto** windows = SDL_GetWindows(&count);
    if (!windows)
    {
        return {};
    }

    std::vector<std::uint32_t> result;
    result.reserve(count);
    for (int index = 0; index < count; ++index)
    {
        result.push_back(SDL_GetWindowID(windows[index]));
    }
    SDL_free(windows);
    return result;
}

void set_vsync(window_context& ctx, bool enabled)
{
    ctx.vsync = enabled;
    if (device_of(ctx))
    {
        if (device_of(ctx)->activate(ctx.window))
        {
            device_of(ctx)->set_vsync(enabled);
        }
    }
    else
    {
#ifndef __EMSCRIPTEN__ // See render_device::set_vsync().
        SDL_SetRenderVSync(ctx.renderer, enabled ? 1 : 0);
#endif
    }
}

void window_init(window_context& ctx, unsigned w, unsigned h,
                 SDL_WindowFlags options)
{
    const char* setting = std::getenv("CIRCLE_RENDERER");
    const std::string_view backend = setting ? setting : "auto";
    if (backend != "auto" && backend != "opengl" && backend != "raster")
    {
        throw std::runtime_error(
            "CIRCLE_RENDERER must be auto, opengl or raster");
    }
#ifdef __EMSCRIPTEN__
    // Every SDL window binds to the same page canvas, so creating a second one
    // would resize and rebind the first window's canvas and WebGL context.
    if (!window_ids().empty())
    {
        throw std::runtime_error(
            "Emscripten supports a single Circle window per page");
    }
#endif
    const auto flags =
        SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY | options;
    if (backend != "raster")
    {
        try
        {
#ifdef __EMSCRIPTEN__
            ctx.window =
                SDL_CreateWindow("circle", w, h, flags | SDL_WINDOW_OPENGL);
            device_of(ctx) = render_device::acquire(ctx.window);
#else
            device_of(ctx) = render_device::acquire();
            ctx.window =
                SDL_CreateWindow("circle", w, h, flags | SDL_WINDOW_OPENGL);
#endif
            if (!ctx.window || !begin_frame(ctx))
            {
                throw std::runtime_error(std::string("OpenGL window: ") +
                                         SDL_GetError());
            }
        }
        catch (const std::exception& error)
        {
            window_destroy(ctx);
            if (backend == "opengl")
            {
                throw;
            }
            report_diagnostic(
                {diagnostic_category::other,
                 std::string{"GPU unavailable, painting with the CPU: "} +
                     error.what()});
        }
    }
    if (!ctx.window)
    {
        try
        {
            ctx.window = SDL_CreateWindow("circle", w, h, flags);
            if (!ctx.window)
            {
                throw std::runtime_error(SDL_GetError());
            }
            ctx.renderer = SDL_CreateRenderer(ctx.window, nullptr);
            if (!ctx.renderer || !begin_frame(ctx))
            {
                throw std::runtime_error(std::string("Raster window: ") +
                                         SDL_GetError());
            }
        }
        catch (...)
        {
            window_destroy(ctx);
            throw;
        }
    }
    ctx.id = SDL_GetWindowID(ctx.window);
    set_vsync(ctx, false);
}

void window_resize(window_context& ctx, unsigned w, unsigned h)
{
    int current_w{}, current_h{};
    SDL_GetWindowSize(ctx.window, &current_w, &current_h);
    if (w > 0 && h > 0 &&
        (current_w != static_cast<int>(w) || current_h != static_cast<int>(h)))
    {
        SDL_SetWindowSize(ctx.window, w, h);
    }
}

bool window_sync(window_context& ctx)
{
    return SDL_SyncWindow(ctx.window);
}

bool window_size_in_pixels(window_context& ctx, int& width, int& height)
{
    return SDL_GetWindowSizeInPixels(ctx.window, &width, &height);
}

bool begin_frame(window_context& ctx)
{
    int pw{}, ph{}, w{}, h{};
    if (!SDL_GetWindowSizeInPixels(ctx.window, &pw, &ph) ||
        !SDL_GetWindowSize(ctx.window, &w, &h) || pw <= 0 || ph <= 0 ||
        w <= 0 || h <= 0)
    {
        return false;
    }
    if (device_of(ctx))
    {
        if (!device_of(ctx)->activate(ctx.window))
        {
            release_surface(ctx);
            device_of(ctx)->shutdown();
            device_of(ctx) = render_device::acquire(ctx.window);
            if (!device_of(ctx)->activate(ctx.window))
            {
                throw std::runtime_error("Cannot restore the OpenGL context");
            }
        }
        // The default framebuffer belongs to the current window, not to Ganesh.
        device_of(ctx)->reset_state();
        device_of(ctx)->set_vsync(ctx.vsync);
    }
    if (!ctx.surface || ctx.surface->width() != pw ||
        ctx.surface->height() != ph)
    {
        release_surface(ctx);
        if (ctx.texture)
        {
            SDL_DestroyTexture(std::exchange(ctx.texture, nullptr));
        }
        auto surface = device_of(ctx) ? device_of(ctx)->framebuffer(pw, ph)
                                      : make_surface(ctx, pw, ph);
        if (!surface)
        {
            throw std::runtime_error(
                "Cannot allocate the window render surface");
        }
        ctx.surface = surface.release();
        ctx.canvas = ctx.surface->getCanvas();
        if (!device_of(ctx))
        {
            ctx.texture =
                SDL_CreateTexture(ctx.renderer, native_pixel_format,
                                  SDL_TEXTUREACCESS_STREAMING, pw, ph);
            if (!ctx.texture)
            {
                release_surface(ctx);
                throw std::runtime_error(
                    std::string("Cannot allocate the window texture: ") +
                    SDL_GetError());
            }
        }
    }
    ctx.device_pixel_ratio = static_cast<float>(pw) / w;
    ctx.canvas->restoreToCount(1);
    ctx.canvas->resetMatrix();
    ctx.canvas->scale(static_cast<float>(pw) / w, static_cast<float>(ph) / h);
    return true;
}

void window_destroy(window_context& ctx) noexcept
{
    release_surface(ctx);
    if (ctx.texture)
    {
        SDL_DestroyTexture(std::exchange(ctx.texture, nullptr));
    }
    if (ctx.renderer)
    {
        SDL_DestroyRenderer(std::exchange(ctx.renderer, nullptr));
    }
    // Keep the shared GL context current on its resource window during
    // teardown.
    if (device_of(ctx))
    {
        device_of(ctx)->submit();
#ifdef __EMSCRIPTEN__
        // The WebGL context lives on this window's canvas.
        device_of(ctx)->shutdown();
#else
        // Force a switch away from this drawable before destroying it.
        SDL_GL_MakeCurrent(ctx.window, nullptr);
        device_of(ctx)->activate();
#endif
    }
    if (ctx.window)
    {
        SDL_DestroyWindow(std::exchange(ctx.window, nullptr));
    }
    device_of(ctx).reset();
}

void window_show(window_context& ctx, bool show) noexcept
{
    if (show)
    {
        SDL_ShowWindow(ctx.window);
    }
    else
    {
        SDL_HideWindow(ctx.window);
    }
}

std::string renderer_name(const window_context& ctx)
{
    return device_of(ctx) ? "Skia Ganesh / OpenGL / " + device_of(ctx)->name()
                          : "Skia raster";
}

bool hardware_accelerated(const window_context& ctx)
{
    return device_of(ctx) && device_of(ctx)->hardware();
}

void flush(window_context& ctx) noexcept
{
    if (!ctx.surface)
    {
        return;
    }
    if (device_of(ctx))
    {
        device_of(ctx)->submit();
        SDL_GL_SwapWindow(ctx.window);
    }
    else
    {
        SkPixmap pixmap;
        if (ctx.surface->peekPixels(&pixmap))
        {
            SDL_UpdateTexture(ctx.texture, nullptr, pixmap.addr(),
                              pixmap.rowBytes());
            ctx.uploaded_bytes += pixmap.computeByteSize();
        }
        SDL_SetRenderTarget(ctx.renderer, nullptr);
        SDL_RenderTexture(ctx.renderer, ctx.texture, nullptr, nullptr);
        SDL_RenderPresent(ctx.renderer);
    }
    ++ctx.presented_frames;
}

#ifdef __EMSCRIPTEN__
namespace {
std::unordered_set<SDL_TimerID>& started_timers()
{
    static std::unordered_set<SDL_TimerID> ids;
    return ids;
}
} // namespace

SDL_TimerID start_timer(uint32_t msec, timer_clb clb, void* param)
{
    const auto id = SDL_AddTimer(msec, clb, param);
    if (id)
    {
        started_timers().insert(id);
    }
    return id;
}

bool stop_timer(SDL_TimerID id)
{
    started_timers().erase(id);
    return SDL_RemoveTimer(id);
}

void stop_all_timers()
{
    // One-shot timers that already fired are gone; removing them just fails.
    for (const auto id : std::exchange(started_timers(), {}))
    {
        SDL_RemoveTimer(id);
    }
}
#else
SDL_TimerID start_timer(uint32_t msec, timer_clb clb, void* param)
{
    return SDL_AddTimer(msec, clb, param);
}

bool stop_timer(SDL_TimerID id)
{
    return SDL_RemoveTimer(id);
}
#endif

} // namespace circle::gfx
