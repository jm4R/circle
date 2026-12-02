#pragma once

#include <cstdint>
#include <memory>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;
struct SDL_KeyboardEvent;
using SDL_TimerID = unsigned;

class SkCanvas;
class SkSurface;
class SkTypeface;
class SkFontMgr;
class GrDirectContext;

namespace circle { class runtime; }

namespace circle::gfx {

class render_device;

struct context
{
    circle::runtime* runtime_service{};
    std::shared_ptr<render_device> device;
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SkCanvas* canvas{};
    SkSurface* surface{};
    float opacity{1.0f};
    float device_pixel_ratio{1.0f};
    std::uint32_t clear_color{0xffffffff};
};

inline float clamp_opacity(float opacity)
{
    if (!(opacity > 0.0f))
    {
        return 0.0f;
    }
    if (opacity >= 1.0f)
    {
        return 1.0f;
    }
    return opacity;
}

inline std::uint8_t apply_opacity(std::uint8_t alpha, float opacity)
{
    return static_cast<std::uint8_t>(alpha * clamp_opacity(opacity) + 0.5f);
}

struct window_context : public context
{
    SDL_Window* window{};
    std::uint32_t id{};
    bool vsync{};
    std::uint64_t presented_frames{};
    std::uint64_t uploaded_bytes{};
};

struct font_context
{
    SkTypeface* typeface{};
    float size{12.0f};
};

using event = SDL_Event;
using timer_id = SDL_TimerID;

} // namespace circle::gfx
