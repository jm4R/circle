#pragma once

#include <cstdint>

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;
using SDL_TimerID = unsigned;

class SkCanvas;
class SkSurface;
class SkTypeface;
class SkFontMgr;

namespace circle::sdl {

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
    std::uint32_t id;
};


enum font_style
{
    font_style_normal = 0x00,
    font_style_bold = 0x01,
    font_style_italic = 0x02,
    font_style_underline = 0x04,
    font_style_strikethrough = 0x08
};

struct font_context
{
    SkTypeface* typeface{};
    float size{12.0f};
    font_style style{};
};

struct fonts_context
{
    SkFontMgr* manager{};
};

using event = SDL_Event;
using timer_id = SDL_TimerID;

} // namespace circle::sdl