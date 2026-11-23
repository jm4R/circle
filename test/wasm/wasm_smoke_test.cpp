// Browser smoke test, run by emrun with the renderer ("opengl" or "raster")
// as its argument: renders a window, checks its pixels, clicks it through
// SDL's event queue, activates a button through its ARIA DOM mirror and exits
// via application::quit().

#include <circle/application.hpp>
#include <circle/controls/button.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/sdl_input_adapter.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include "private/gfx.hpp"

#include <SDL3/SDL.h>
#include <emscripten/emscripten.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

namespace {

using namespace circle;

constexpr color idle_color{0x2060c0};
constexpr color clicked_color{0xc04020};
constexpr float probe_x = 100;
constexpr float probe_y = 80;

void check(bool condition, const char* failure)
{
    if (!condition)
    {
        std::printf("FAIL: %s\n", failure);
        std::fflush(stdout);
        emscripten_force_exit(EXIT_FAILURE);
    }
}

bool shows_color(window& target, color expected)
{
    const auto pixels = target.snapshot().read_pixels();
    if (!pixels)
    {
        return false;
    }
    const auto x = static_cast<std::size_t>(probe_x * pixels.width /
                                            static_cast<float>(target.width));
    const auto y = static_cast<std::size_t>(probe_y * pixels.height /
                                            static_cast<float>(target.height));
    const auto* pixel = pixels.data.data() + y * pixels.row_bytes + x * 4;
    const auto channel = [&](int index) {
        return static_cast<int>(std::to_integer<std::uint8_t>(pixel[index]));
    };
    return channel(0) == expected.r && channel(1) == expected.g &&
           channel(2) == expected.b && channel(3) == expected.a;
}

void post_mouse(SDL_WindowID window, Uint32 type)
{
    SDL_Event value{};
    value.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION)
    {
        value.motion.windowID = window;
        value.motion.x = probe_x;
        value.motion.y = probe_y;
    }
    else
    {
        value.button.windowID = window;
        value.button.button = SDL_BUTTON_LEFT;
        value.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        value.button.x = probe_x;
        value.button.y = probe_y;
    }
    check(gfx::event_push(value), "cannot post a mouse event");
}

bool main_loop_uses_animation_frames()
{
    int mode{}, value{};
    emscripten_get_main_loop_timing(&mode, &value);
    return mode == EM_TIMING_RAF && value == 1;
}

} // namespace

int main(int argc, char* argv[])
{
    check(argc == 2, "usage: circle-wasm-smoke-test opengl|raster");
    const std::string_view renderer = argv[1];
    setenv("CIRCLE_RENDERER", argv[1], 1);

    application app;
    SDL_Event touch{};
    touch.type = SDL_EVENT_FINGER_DOWN;
    touch.tfinger.x = 100.f / 319.f;
    touch.tfinger.y = 80.f / 239.f;
    auto position = to_circle_event(touch, {320, 240}).pointer.position;
    check(std::abs(position.x - 100.f) < .0001f &&
              std::abs(position.y - 80.f) < .0001f,
          "browser touch normalization changed logical coordinates");
    touch.tfinger.x = touch.tfinger.y = 1;
    position = to_circle_event(touch, {320, 240}).pointer.position;
    check(position == point{319, 239}, "touch endpoint is outside the canvas");
    position = to_circle_event(touch, {1, 1}).pointer.position;
    check(position == point{}, "single-pixel touch extent is not at zero");

    window main_window{320, 240};
    const auto backend = main_window.renderer_name();
    std::printf("renderer: %s\n", backend.c_str());
    check(backend.find(renderer == "opengl" ? "Ganesh" : "raster") !=
              std::string::npos,
          "the requested renderer is not in use");
    // The test browser renders through SwiftShader (see CMakeLists.txt).
    check(!main_window.hardware_accelerated(),
          "a software renderer was reported as hardware accelerated");

    auto surface = main_window.content_item->add<rectangle>();
    surface->anchors.fill(surface->parent);
    surface->color = idle_color;
    auto area = surface->add<mouse_area>();
    area->anchors.fill(area->parent);
    int clicks{};
    area->clicked.connect([&] {
        ++clicks;
        surface->color = clicked_color;
    });

    auto accessible_button = main_window.content_item->add<button>();
    accessible_button->text = "Smoke";
    accessible_button->x = 240;
    accessible_button->y = 190;
    accessible_button->width = 70;
    accessible_button->height = 40;
    int accessible_clicks{};
    accessible_button->clicked.connect([&] { ++accessible_clicks; });

    int step{};
    timer driver;
    driver.interval = 250;
    driver.repeat = true;
    driver.triggered.connect([&] {
        switch (step++)
        {
        case 0:
        {
            check(main_loop_uses_animation_frames(),
                  "main loop is not paced by requestAnimationFrame");
            check(shows_color(main_window, idle_color),
                  "initial frame has an unexpected color");
            const auto id = gfx::window_ids().front();
            post_mouse(id, SDL_EVENT_MOUSE_MOTION);
            post_mouse(id, SDL_EVENT_MOUSE_BUTTON_DOWN);
            post_mouse(id, SDL_EVENT_MOUSE_BUTTON_UP);
            break;
        }
        case 1:
        {
            check(clicks == 1, "the click was not delivered");
            check(shows_color(main_window, clicked_color),
                  "frame after the click has an unexpected color");
            check(main_loop_uses_animation_frames(),
                  "main loop left requestAnimationFrame after rendering");
            const int mirrored = EM_ASM_INT({
                var element = document.querySelector(
                    '[role="button"][aria-label="Smoke"]');
                if (!element)
                {
                    return 0;
                }
                element.click();
                return 1;
            });
            check(mirrored == 1, "the ARIA mirror lacks the button");
            break;
        }
        case 2:
            check(accessible_clicks == 1,
                  "the ARIA mirror did not activate the button");
            std::printf("PASS\n");
            std::fflush(stdout);
            app.quit();
            break;
        default:
            break;
        }
    });
    driver.start();

    main_window.show();
    return app.exec();
}
