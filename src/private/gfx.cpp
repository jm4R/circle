#include "gfx.hpp"

#include <SDL3/SDL.h>
#include <include/codec/SkCodec.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkData.h>
#include <include/core/SkSurface.h>

#include <cassert>
#include <memory>

namespace circle::gfx {

namespace {

SDL_Renderer* renderer(context& ctx)
{
    SDL_SetRenderTarget(ctx.renderer, ctx.texture);
    return ctx.renderer;
}

} // namespace

void init_engine()
{
    const auto res = SDL_Init(SDL_INIT_VIDEO);
    if (!res)
        throw "Could not init SDL";
}

void destroy_engine() noexcept
{
    SDL_Quit();
}

void event_wait(event& ev)
{
    SDL_WaitEvent(&ev);
}

bool event_poll(event& ev)
{
    return SDL_PollEvent(&ev);
}

void event_push(event ev)
{
    SDL_PushEvent(&ev);
}

void set_vsync(window_context& ctx, bool enabled)
{
    SDL_SetRenderVSync(ctx.renderer, enabled ? 1 : 0);
}

void window_init(window_context& ctx, unsigned w, unsigned h)
{
    ctx.window = SDL_CreateWindow("circle", w, h,
                                  SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);

    int val;
    if (!ctx.window)
        throw "Could not create SDL window";

    ctx.renderer = SDL_CreateRenderer(ctx.window, nullptr);
    SDL_SetRenderVSync(ctx.renderer, 0);

    if (!ctx.renderer)
        throw "Could not create SDL renderer";

    SDL_SetRenderDrawBlendMode(ctx.renderer, SDL_BLENDMODE_BLEND);

    ctx.id = SDL_GetWindowID(ctx.window);

    ctx.texture = SDL_CreateTexture(ctx.renderer, SDL_PIXELFORMAT_BGRA32,
                                    SDL_TEXTUREACCESS_STREAMING, w, h);

    sk_sp<SkSurface> surface =
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
    ctx.surface = surface.release();
    ctx.canvas = ctx.surface->getCanvas();
}

void window_resize(window_context& ctx, unsigned int w, unsigned int h) noexcept
{
    if (ctx.surface)
    {
        ctx.surface->unref();
    }
    if (ctx.texture)
    {
        SDL_DestroyTexture(ctx.texture);
    }
    assert(ctx.renderer);

    ctx.texture = SDL_CreateTexture(ctx.renderer, SDL_PIXELFORMAT_BGRA32,
                                    SDL_TEXTUREACCESS_STREAMING, w, h);
    sk_sp<SkSurface> surface =
        SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h));
    ctx.surface = surface.release();
    ctx.canvas = ctx.surface->getCanvas();
}

void window_destroy(window_context& ctx) noexcept
{
    if (ctx.surface)
    {
        ctx.surface->unref();
        ctx.surface = nullptr;
        ctx.canvas = nullptr;
    }
    if (ctx.texture)
    {
        SDL_DestroyTexture(ctx.texture);
        ctx.texture = nullptr;
    }
    SDL_DestroyRenderer(ctx.renderer);
    SDL_DestroyWindow(ctx.window);
    ctx.renderer = nullptr;
}

void window_show(window_context& ctx, bool show) noexcept
{
    if (show)
        SDL_ShowWindow(ctx.window);
    else
        SDL_HideWindow(ctx.window);
}

void texture_destroy(context& ctx) noexcept
{
    if (ctx.surface)
    {
        ctx.surface->unref();
        ctx.surface = nullptr;
        ctx.canvas = nullptr;
    }
    if (ctx.texture)
    {
        SDL_DestroyTexture(ctx.texture);
        ctx.texture = nullptr;
    }
    ctx.renderer = nullptr;
}

void image_init(context& ctx, context& src_context,
                const char* file_path) noexcept
{
    ctx.renderer = src_context.renderer;

    sk_sp<SkData> data = SkData::MakeFromFileName(file_path);
    if (!data)
        return;

    std::unique_ptr<SkCodec> codec = SkCodec::MakeFromData(data);
    if (!codec)
        return;

    const SkImageInfo info = codec->getInfo()
                                 .makeColorType(kN32_SkColorType)
                                 .makeAlphaType(kPremul_SkAlphaType);
    sk_sp<SkSurface> surface = SkSurfaces::Raster(info);
    if (!surface)
        return;

    SkPixmap pixmap;
    if (surface->peekPixels(&pixmap))
        codec->getPixels(pixmap);

    ctx.surface = surface.release();
    ctx.canvas = ctx.surface->getCanvas();
}

void flush(context& ctx) noexcept
{
    SkPixmap pixmap;
    if (ctx.surface->peekPixels(&pixmap))
    {
        SDL_UpdateTexture(ctx.texture, nullptr, pixmap.addr(),
                          pixmap.rowBytes());
    }

    SDL_SetRenderTarget(ctx.renderer, nullptr);
    SDL_RenderTexture(ctx.renderer, ctx.texture, nullptr, nullptr);

    SDL_RenderPresent(ctx.renderer);
}

void clear(context& ctx) noexcept
{
    if (ctx.canvas)
    {
        std::uint8_t r, g, b, a;
        SDL_GetRenderDrawColor(ctx.renderer, &r, &g, &b, &a);
        ctx.canvas->clear(SkColorSetARGB(a, r, g, b));
    }
}

void set_color(context& ctx, std::uint8_t r, std::uint8_t g, std::uint8_t b,
               std::uint8_t a) noexcept
{
    SDL_SetRenderDrawColor(renderer(ctx), r, g, b, a);
}

SDL_TimerID start_timer(uint32_t msec, timer_clb clb, void* param)
{
    return SDL_AddTimer(msec, clb, param);
}

bool stop_timer(SDL_TimerID id)
{
    return SDL_RemoveTimer(id);
}

} // namespace circle::gfx
