# Integrating Circle with an external framework

This document describes the integration surface that exists today and the
remaining work required for a complete Qt, Godot, or custom-engine adapter.

## Support status

Circle currently supports an externally scheduled, offscreen scene when the
host consumes a CPU framebuffer. It does not yet support adopting a host-owned
window, OpenGL context, framebuffer object, or texture.

| Integration capability | Status |
| --- | --- |
| Host owns the event loop and decides when to render | Supported with the limitations below |
| Render into Circle-owned CPU memory | Supported |
| Render into host-owned CPU memory | Supported |
| Inject pointer, wheel, key, and committed-text events | Supported through platform-neutral events |
| Inject IME preedit/composition | Routable; built-in text editing does not render preedit yet |
| Host cursor and text-input services | Supported by subclassing `scene` |
| Animated controls and timers in a non-SDL event loop | Not yet a supported end-to-end path |
| Adopt a host-native window | Not supported |
| Adopt a host-owned OpenGL/OpenGL ES context or FBO | Not supported |
| Export a native GL texture from `texture_target` | Not supported |

The current public boundary is therefore useful for CPU compositing, tests,
server-side rendering, screenshots, and hosts that can upload an RGBA buffer.
It is not yet a zero-copy GPU embedding API.

## Current architecture

```mermaid
flowchart LR
    HostLoop[Host event loop]
    HostEvents[Qt / Godot / native input]
    Adapter[Host event adapter]
    Scene[Circle scene]
    Raster[raster_target]
    Buffer[Host or Circle CPU buffer]
    HostWindow[Host window / compositor]

    HostEvents --> Adapter -->|neutral Circle events| Scene
    Scene -- update_requested --> HostLoop
    HostLoop -- render_if_needed --> Scene
    Scene --> Raster --> Buffer --> HostWindow
```

The host owns scheduling and presentation. Circle owns the item tree, focus,
input routing, theme, popup overlay, and dirty state. `render_target` owns the
per-frame rendering destination, but only its raster implementations currently
have a complete public interoperability contract.

## Runtime lifetime

Create one `circle::application` before scenes and destroy it after all Circle
objects. An embedded application does not call `application::exec()`; the host
continues to own its event loop.

```cpp
circle::application circle_runtime;
circle::scene ui{logical_width, logical_height};

// Build the item tree here.
```

This is currently more than a lightweight runtime token:

- construction initializes SDL video and the font database;
- it installs the default SDL-timer-based animation driver;
- destruction shuts down Circle graphics devices and calls `SDL_Quit()`;
- text rendering, timers, shortcuts, and animations refer to the global
  `circle::app` singleton.

Consequently, the embedding host must coordinate SDL lifetime with Circle.
Multiple independent Circle runtimes in one process are not supported. A host
that cannot allow Circle to initialize and shut down SDL needs a future
runtime/services split before it can use this path safely.

## Driving raster rendering from the host loop

The host can let `raster_target` own the pixels:

```cpp
circle::raster_target target{logical_width, logical_height, dpr};
```

Alternatively, it can provide writable memory. The buffer must remain alive
for at least as long as the target and use premultiplied RGBA8888 pixels:

```cpp
const auto pixel_width = static_cast<std::uint32_t>(
    std::ceil(logical_width * dpr));
const auto pixel_height = static_cast<std::uint32_t>(
    std::ceil(logical_height * dpr));
const std::size_t row_bytes = std::size_t{pixel_width} * 4;

std::vector<std::byte> pixels(row_bytes * pixel_height);
circle::raster_target target{pixels.data(), pixel_width, pixel_height,
                             row_bytes, dpr};
```

Connect scene invalidation to the host's redraw request. Schedule the initial
frame explicitly because a newly constructed scene starts pending:

```cpp
ui.update_requested += [&host] { host.request_frame(); };
host.request_frame();
```

Render only from the host's render callback, on the same thread that owns the
scene:

```cpp
void host_render_callback()
{
    const auto result = ui.render_if_needed(target);
    if (result == circle::render_result::rendered)
    {
        host.upload_premultiplied_rgba(target.pixels(), target.pixel_width(),
                                       target.pixel_height(),
                                       target.row_bytes());
        host.present();
    }
}
```

`update_requested` is coalesced: it is emitted only on a clean-to-pending
transition. A failed target leaves the scene pending. `render()` forces a frame,
while `render_if_needed()` returns `up_to_date` for a clean scene.

The host is responsible for updating `scene::width`, `scene::height`, target
size, and DPR together when its drawable changes.

## Input integration available today

Scene routing and its public event payloads are independent of SDL. A host
adapter translates native coordinates and state directly into Circle values:

```cpp
circle::pointer_event pointer;
pointer.type = circle::pointer_event_type::move;
pointer.device = circle::pointer_device_type::mouse;
pointer.id = 0;
pointer.position = {logical_x, logical_y};
pointer.buttons = left_pressed ? circle::mouse_buttons::left
                               : circle::mouse_buttons::none;
pointer.modifiers = shift_pressed ? circle::key_modifiers::shift
                                  : circle::key_modifiers::none;
ui.send_pointer_event(pointer);
```

Use `press`, `release`, and `cancel` for the other pointer transitions.
`button` is the button changed by the event; `buttons` is the complete set
pressed after the transition. Pointer IDs remain stable during a gesture.
Mouse, touch, and pen share the same entry point.

Wheel, key, committed text, and IME composition have focused entry points:

```cpp
circle::wheel_event wheel;
wheel.position = {logical_x, logical_y};
wheel.pixel_delta = {0, pixel_delta_y};
wheel.angle_delta = {0, step_delta_y};
ui.send_wheel_event(wheel);

circle::key_event key;
key.type = circle::key_event_type::press;
key.key = circle::key_code::return_key;
key.scancode = native_scan_code;
key.modifiers = circle::key_modifiers::control;
ui.send_key_event(key);

circle::text_input_event committed{"Zażółć"};
ui.send_text_input_event(committed);

circle::input_method_event preedit{"ź", selection_start, selection_length};
ui.send_input_method_event(preedit);
```

Coordinates and pixel deltas use logical scene units, not physical framebuffer
pixels. `angle_delta` uses wheel steps; a Qt adapter divides
`QWheelEvent::angleDelta()` by 120. Text and preedit payloads are owned UTF-8
strings. Built-in `text_edit` consumes committed text but currently ignores
preedit; a custom focused item can handle the composition event.

`send_key_event()` copies shortcut or bubbling consumption back through
`key.accepted`. Pointer controls communicate consumption through grab state.

An SDL-based external host can reuse the optional adapter:

```cpp
#include <circle/sdl_input_adapter.hpp>

circle::send_sdl_input_event(ui, native_sdl_event);
```

It translates mouse, touch, pen, wheel, key, committed-text, and SDL
text-editing events. `sdl_input_window_id()` helps with multiple SDL windows.
Foreign frameworks need neither this header nor SDL event structures.

## Cursor and text-input services

An external host can subclass `scene` and forward platform requests:

```cpp
class host_scene final : public circle::scene
{
public:
    host_scene(host_services& host, circle::unit width, circle::unit height)
        : scene{width, height}, host_{host}
    {
    }

    void start_text_input() override { host_.start_text_input(); }
    void stop_text_input() override { host_.stop_text_input(); }
    void set_cursor(const char* name) override { host_.set_cursor(name); }

private:
    host_services& host_;
};
```

The host owns the referenced service and must keep it alive longer than the
scene. `start_text_input()` and `stop_text_input()` tell the host when its IME
should be active. Composition events can be delivered through the neutral API,
but built-in preedit visualization and candidate-rectangle communication are
not implemented yet.

## Animations and timers

Do not claim full interactive embedding yet.

`animation_driver::advance()` is protected, so a custom driver can expose a
host tick and can be installed with `application::install_animation_driver()`.
However, Circle does not yet expose a complete public contract for continuous
frame demand. `timer` also posts private timer events into SDL's event queue,
and the default animation driver depends on that queue being dispatched by
`application::exec()`.

For the currently supported raster integration, either:

- use a static scene; or
- disable theme animations and avoid features backed by `circle::timer`.

The offscreen example uses the second approach. Polling and forwarding Circle's
private SDL timer events from another framework is possible as an application-
specific workaround, but it is not a stable public integration API.

## Why `texture_target` is not external GPU integration

`texture_target` allocates a GPU surface on Circle's own `gfx::render_device`.
Its result is an opaque `gfx::texture`; the public API supports Circle drawing
and synchronous `read_pixels()`, but does not expose a native texture ID or a
host-device sharing contract.

A custom `render_target` can populate `gfx::context` with a host-created Skia
surface, but this is not sufficient for supported GPU embedding:

- `gfx::render_device` and device-aware texture access are private;
- effect and layer intermediates cannot adopt the host's Ganesh device;
- context activation, framebuffer binding, state restoration, submission,
  device loss, and shutdown ownership have no public descriptor;
- `gfx::context` is an internal drawing structure, not a stabilized native
  integration contract.

Treat such a custom target as experimental application-local code, not as a
portable Circle adapter.

## Missing pieces for complete framework integration

The following work is required before a Qt/Godot/custom-engine guide can offer
windowed, animated, zero-copy GPU embedding:

1. A host-driven animation/timer API with observable continuous-frame demand.
2. Runtime and font services that do not require Circle to own SDL lifetime.
3. Complete IME preedit rendering and candidate-rectangle services.
4. An external OpenGL/OpenGL ES device descriptor covering context activation,
   procedure lookup, identity, loss, submission, and ownership.
5. An external FBO/texture target with size, DPR, format, samples, stencil,
   origin, clear policy, and GL-state restoration metadata.
6. A public zero-copy result or direct-to-host-target path.
7. A real adapter example and tests for resize, input, effects, device loss,
   and every supported shutdown order.

These correspond primarily to Phases 6-8 of the
[external rendering implementation plan](external-rendering-implementation-plan.md).
Until they land, the supported external path is host-scheduled raster
rendering, not adoption of a foreign window or GPU context.
