#pragma once

#include <cstdint>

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

namespace circle::gfx {

struct context
{
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SkCanvas* canvas{};
    SkSurface* surface{};
};

struct window_context : public context
{
    SDL_Window* window{};
    std::uint32_t id{};
};

struct font_context
{
    SkTypeface* typeface{};
    float size{12.0f};
};

using event = SDL_Event;
using timer_id = SDL_TimerID;

} // namespace circle::gfx