#pragma once

#include <circle/utils/gfx.hpp>

#include <private/context_access.hpp>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_render.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class SkSurface;

namespace circle::gfx {

using event = SDL_Event;

struct window_context : context
{
    SDL_Window* window{};
    // Only for windows that draw on the CPU.
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SkSurface* surface{};
    std::uint32_t id{};
    bool vsync{};
    std::uint64_t presented_frames{};
    std::uint64_t uploaded_bytes{};
};

struct size
{
    float w, h;
};

// base
void init_engine(bool initialize_sdl);
void destroy_engine(bool quit_sdl) noexcept;

// events
void event_wait(event& ev);
bool event_wait_timeout(event& ev, int timeout_ms);
bool event_poll(event& ev); // returns true if event was available
bool event_push(event ev);
std::vector<std::uint32_t> window_ids();

void set_vsync(window_context& ctx, bool enabled);

// window
void window_init(window_context& ctx, unsigned w, unsigned h,
                 SDL_WindowFlags options = SDL_WINDOW_RESIZABLE);
void window_resize(window_context& ctx, unsigned w, unsigned h);
bool window_sync(window_context& ctx);
bool window_size_in_pixels(window_context& ctx, int& width, int& height);
bool begin_frame(window_context& ctx);
std::string renderer_name(const window_context& ctx);
bool hardware_accelerated(const window_context& ctx);
void window_destroy(window_context& ctx) noexcept;
void window_show(window_context& ctx, bool show) noexcept;

// rendering
void flush(window_context& ctx) noexcept;

using timer_clb = std::uint32_t (*)(void* param, SDL_TimerID id,
                                    std::uint32_t msec);
SDL_TimerID start_timer(std::uint32_t msec, timer_clb clb, void* param);
bool stop_timer(SDL_TimerID id);
#ifdef __EMSCRIPTEN__
// Pending browser timeouts would fire into an exited runtime.
void stop_all_timers();
#endif

} // namespace circle::gfx
