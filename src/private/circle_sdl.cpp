#include "circle_sdl.hpp"

#include <SDL3/SDL.h>
#include <include/codec/SkCodec.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkData.h>
#include <include/core/SkFont.h>
#include <include/core/SkFontMetrics.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkImage.h>
#include <include/core/SkPaint.h>
#include <include/core/SkPath.h>
#include <include/core/SkRRect.h>
#include <include/core/SkShader.h>
#include <include/core/SkStream.h>
#include <include/core/SkSurface.h>
#include <include/core/SkTypeface.h>
#include <include/ports/SkFontMgr_data.h>
#include <include/ports/SkFontMgr_empty.h>

#include <cassert>
#include <cstring>
#include <memory>
#include <string>

namespace circle::sdl {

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

bool is_init(context& ctx) noexcept
{
    return ctx.renderer != nullptr;
}

void event_wait(event& ev)
{
    SDL_WaitEvent(&ev);
}

void event_push(event ev)
{
    SDL_PushEvent(&ev);
}

void window_init(window_context& ctx, unsigned w, unsigned h)
{
    ctx.window = SDL_CreateWindow("circle", w, h,
                                  SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);

    int val;
    if (!ctx.window)
        throw "Could not create SDL window";

    ctx.renderer = SDL_CreateRenderer(ctx.window, nullptr);
    SDL_SetRenderVSync(ctx.renderer, 0); // TODO: configurable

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

void texture_init(context& ctx, context& src_context, int w, int h) noexcept
{
    ctx.renderer = src_context.renderer;
    SkImageInfo info = SkImageInfo::MakeN32Premul(w, h);
    sk_sp<SkSurface> surface = SkSurfaces::Raster(info);
    if (surface)
    {
        ctx.surface = surface.release();
        ctx.canvas = ctx.surface->getCanvas();
    }
}

void texture_destroy(context& ctx) noexcept
{
    if (ctx.surface)
    {
        delete ctx.surface;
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

size texture_size(context& ctx) noexcept
{
    size res{};
    SDL_GetTextureSize(ctx.texture, &res.w, &res.h);
    return res;
}

void image_init(context& ctx, context& src_context, const char* file_path) noexcept
{
    ctx.renderer = src_context.renderer;

    // Load image using Skia
    sk_sp<SkData> data = SkData::MakeFromFileName(file_path);
    if (data)
    {
        std::unique_ptr<SkCodec> codec = SkCodec::MakeFromData(data);
        if (codec)
        {
            SkImageInfo info = codec->getInfo().makeColorType(kN32_SkColorType).makeAlphaType(kPremul_SkAlphaType);
            sk_sp<SkSurface> surface = SkSurfaces::Raster(info);

            if (surface)
            {
                SkPixmap pixmap;
                if (surface->peekPixels(&pixmap))
                {
                    codec->getPixels(pixmap);
                }

                ctx.surface = surface.release();
                ctx.canvas = ctx.surface->getCanvas();

                // Create SDL texture for compatibility
                ctx.texture = SDL_CreateTexture(ctx.renderer, SDL_PIXELFORMAT_RGBA32,
                                                SDL_TEXTUREACCESS_TARGET, info.width(), info.height());
                SDL_SetTextureBlendMode(ctx.texture, SDL_BLENDMODE_BLEND);
            }
        }
    }
}

void font_init(font_context& font, const char* path, int size) noexcept
{
    sk_sp<SkData> data = SkData::MakeFromFileName(path);
    if (data)
    {
        sk_sp<SkFontMgr> skFontManager = SkFontMgr_New_Custom_Data(SkSpan{&data, 1});
        sk_sp<SkTypeface> typeface = skFontManager->matchFamilyStyle("", SkFontStyle::Normal());
        if (typeface)
        {
            font.typeface = typeface.release();
            font.size = size;
        }
    }
}

void font_init_from_memory(font_context& font, const std::byte* data,
                           std::size_t data_length, int size) noexcept
{
    // TODO: temp code just to work!
    sk_sp<SkData> skData = SkData::MakeWithoutCopy(data, data_length);
    if (skData)
    {
        sk_sp<SkFontMgr> skFontManager = SkFontMgr_New_Custom_Data(SkSpan{&skData, 1});
        sk_sp<SkTypeface> typeface = skFontManager->matchFamilyStyle("Roboto", SkFontStyle::Normal());
        if (typeface)
        {
            font.typeface = typeface.release();
            font.size = size;
        }
    }
}

void font_destroy(font_context& font) noexcept
{
    if (font.typeface)
    {
        font.typeface->unref();
        font.typeface = nullptr;
    }
}

font_style font_set_style(font_context& font, font_style flags) noexcept
{
    font.style = flags;
    return font.style;
}

int font_get_line_height(font_context& font)
{
    SkFont skFont(sk_ref_sp(font.typeface), font.size);
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    return static_cast<int>(metrics.fDescent - metrics.fAscent);
}

int font_get_line_skip(font_context& font)
{
    SkFont skFont(sk_ref_sp(font.typeface), font.size);
    SkFontMetrics metrics;
    skFont.getMetrics(&metrics);
    return static_cast<int>(metrics.fDescent - metrics.fAscent + metrics.fLeading);
}

int font_get_text_width(font_context& font, const char* text)
{
    SkFont skFont(sk_ref_sp(font.typeface), font.size);
    return static_cast<int>(skFont.measureText(text, strlen(text), SkTextEncoding::kUTF8));
}

const char* font_get_family_name(font_context& font)
{
    if (font.typeface)
    {
        SkString familyName;
        font.typeface->getFamilyName(&familyName);
        static thread_local std::string name;
        name = familyName.c_str();
        return name.c_str();
    }
    return "";
}

const char* font_get_style_name(font_context& font)
{
    return "Regular";
}

void fonts_init(fonts_context& ctx)
{
    sk_sp<SkFontMgr> skFontManager = SkFontMgr_New_Custom_Empty();
    ctx.manager = skFontManager.release();
}

void fonts_destroy(fonts_context& ctx)
{
    if (ctx.manager)
    {
        ctx.manager->unref();
    }
}

void fonts_add_memory(fonts_context& ctx, const std::byte* data, std::size_t data_length)
{
    sk_sp<SkData> skData = SkData::MakeWithoutCopy(data, data_length);
    if (skData)
    {
        auto typeface = ctx.manager->makeFromData(skData);
        // TODO unref
        SkFontStyle st;
    }
}

void flush(context& ctx) noexcept
{
    SkPixmap pixmap;
    if (ctx.surface->peekPixels(&pixmap))
    {
        SDL_UpdateTexture(ctx.texture, nullptr, pixmap.addr(), pixmap.rowBytes());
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

void grab_pixels(context& ctx, std::byte* data, int w, int h) noexcept
{
    const auto rect = SDL_Rect{0, 0, w, h};
    auto* surface = SDL_RenderReadPixels(renderer(ctx), &rect);
    assert(surface); // TODO
    memcpy(data, surface->pixels, w * h * 4);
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

} // namespace circle::sdl
