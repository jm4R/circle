---
name: circle-external-hosting
description: Reference for embedding Circle in an external framework that owns the window, event loop, CPU framebuffer or native OpenGL/OpenGL ES context. Use this skill whenever you build or review a Qt/Godot/custom-engine adapter, use `embedded_view`, drive `runtime` and `scene` without `application::exec()`, translate host events, implement cursor/IME/clipboard services, use `raster_target` or `external_opengl_target`, or handle external resize, context loss and shutdown. Do not use it for an ordinary Circle-owned `application` and `window` unless their host boundary is being changed.
---

# Circle external hosting

The public recipe is [docs/external-framework-integration.md](../../../docs/external-framework-integration.md).
Use [examples/external-sdl-host](../../../examples/external-sdl-host/README.md) as the buildable
reference adapter and [docs/rendering-architecture.md](../../../docs/rendering-architecture.md) for
the scheduler and dirty-state contract. For layer/device cache internals, also use
`circle-effects-gpu`.

## Choose the integration level first

For a frame-driven host with a current native GL/GLES context, start with one `embedded_view` per
plugin view. It owns the runtime, scene and current-context target internally; the host only forwards
size, elapsed time and translated events, calls `render()` with its destination FBO bound, and then
presents. Do not assemble the explicit graph below for this common case.

Use explicit `runtime`, `scene` and targets only when the host needs CPU/offscreen output, snapshots,
reactive scheduling or custom GL loader/current-context callbacks.

## Keep advanced ownership roles separate

| Role | Circle type or owner |
|---|---|
| Clock, timers, animations, fonts, shortcuts | `runtime` |
| Tree, focus, overlay, input routing, dirty state | `scene` |
| CPU destination | `raster_target` |
| Borrowed native GL/GLES destination | `external_opengl_device` + `external_opengl_target` |
| Window, native events, scheduling, swap/presentation | external host |

In the advanced path, do not create a `circle::window` merely to host an external scene.
Construct one `runtime` on the thread that will mutate and render the object graph, then construct `scene(runtime, width, height)`.
All Circle objects must die before that runtime. Runtime, scene, input, rendering and borrowed GPU
device operations are thread-affine.

## Drive the host loop

Connect all three scheduling signals:

- `scene::update_requested` schedules a frame on the clean-to-pending transition;
- `runtime::wake_requested` interrupts a host wait when a deadline changes;
- `runtime::continuous_render_changed` enables or disables display-paced ticks.

Pass the raw elapsed clock duration to `runtime::advance()`; it preserves sub-millisecond remainder.
Use `runtime::state().next_timer` as the maximum blocking deadline. Continuous demand means tick at
host/display cadence, not busy-loop. Present only after `render_if_needed(target)` returns
`rendered`; `up_to_date` needs no presentation, while an unavailable target leaves the scene dirty.
Map a host expose/repaint request to forced `scene::render(target)` or call `request_update()`.

The host owns wake primitives, pacing and presentation. An external target submits Circle work but
never swaps buffers or presents CPU memory.

## Translate input and platform services

Translate native input into Circle-owned `pointer_event`, `wheel_event`, `key_event`,
`text_input_event` and `input_method_event` payloads. Positions and pixel deltas are logical scene
units; timestamps are monotonic nanoseconds in the host clock domain or zero. Do not cast framework
key values directly to `key_code`.

Typed `send_*_event()` calls copy `accepted` back to the caller. Circle routes one active pointer
sequence per scene: keep device/ID stable until release or cancel, and call
`cancel_pointer_sequence()` if focus loss or host capture loss can hide the final release.

Subclass `scene` only for narrow platform services:

- cursor selection;
- start/stop text input and logical IME candidate area;
- clipboard read/write.

Do not put polling, timing, rendering or presentation into that subclass. The optional
`sdl_input_adapter` is an example translator, not a requirement for non-SDL hosts.

## Choose the target deliberately

- Use owned `raster_target(width, height, dpr)` or its borrowed-memory constructor for CPU output.
  Borrowed pixels must outlive the target and use premultiplied RGBA8888.
- `texture_target` belongs to Circle's SDL/OpenGL device and requires initialized SDL video. It is
  not the adapter for a foreign GPU context.
- Use `external_opengl_target` for direct rendering into a host-owned native OpenGL/OpenGL ES FBO.
  There is no CPU fallback when this contract is requested.

On resize, update logical `scene.width`/`height` separately from physical framebuffer dimensions and
DPR, replace the target metadata, then request an update. Input and IME coordinates remain logical.

## Borrowed OpenGL lifetime

The host owns the context, FBO attachments, callback data and presentation. Required callbacks make
the context current and resolve procedures; optional save/restore callbacks must be paired. They run
synchronously on the construction thread and must not throw. The host decides which GL state its
callbacks preserve.

On loss or shutdown:

1. stop the host from issuing new frame and input callbacks;
2. destroy scene-side animations, timers, items and cached textures;
3. call `external_opengl_device::invalidate()` while the context can still be made current;
4. destroy targets and remaining Circle textures for that device;
5. destroy the device wrapper on its owner thread;
6. destroy the host FBO, context and window;
7. destroy the Circle runtime.

Recreate both the device and target after context replacement. Device identity prevents reuse of
incompatible layer/effect caches. Never let callback `user_data` or the host context die first
without invalidating the wrapper.

## Current boundary

Supported external paths are CPU memory and direct native OpenGL/OpenGL ES FBO rendering. Circle
does not adopt an existing native window, export a native texture handle, borrow WebGL, route
simultaneous multi-touch, render on a worker thread, or provide Vulkan/Metal/Direct3D adapters.

When changing this boundary, verify the headless native suite, the external SDL host smoke test,
the external GL integration test when a display is available, and both raster/OpenGL WASM smoke
tests when Chromium is available.

## Default `embedded_view` integration

Use one `embedded_view` per independently owned host/plugin view when the host already calls
update and render every frame and makes a native GL/GLES context current. Forward logical size
and DPR, call `update(delta)`, bind a zero-origin destination viewport, then call `render()`.
The host presents afterwards. Do not construct a runtime, scene, target or scheduler for this path.

Several views may share a native context: the internal registry shares only the Ganesh device;
runtime, scene, mutable fonts, timers, event queue and clock remain per view. Plugins must resolve
one shared `circle-core` image. Destroy the view before unloading plugin code. On context loss call
`abandon_context()`; initialize again while the replacement context is current.

`post_event()` is the bounded thread-safe producer path; direct `handle_event()` is owner-thread
synchronous and preserves `accepted`. Install `embedded_platform_services` only for cursor,
clipboard and IME operations the host actually exposes. Missing services are no-ops.

Use the explicit runtime/scene/target sections above only for CPU buffers, offscreen snapshots,
custom GL loaders/callbacks or reactive scheduling.
