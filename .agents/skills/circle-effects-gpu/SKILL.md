---
name: circle-effects-gpu
description: Reference for Circle's visual effects, layer/source capture, Skia Ganesh/OpenGL/WebGL versus raster backends, GPU resource lifetime, DPR/recovery, snapshots and application/window render-loop modes. Use this skill for effects, `item.layer`, `shader_effect_source`, GPU/raster differences, `src/private/gfx.*`, `window::snapshot()`, `CIRCLE_RENDERER`, hardware diagnostics or browser/native frame scheduling. For embedding Circle in a foreign loop or borrowed context, also use `circle-external-hosting`.
---

# Circle effects, layers, and GPU rendering

Full references: [docs/effects.md](../../../docs/effects.md) (public API, Qt correspondence,
cache architecture), [docs/gpu-rendering.md](../../../docs/gpu-rendering.md) (backend selection,
resource lifetime, recovery), [docs/rendering-architecture.md](../../../docs/rendering-architecture.md)
(event loop / render-loop modes),
[docs/external-framework-integration.md](../../../docs/external-framework-integration.md)
(borrowed contexts and host ownership), and
[docs/architecture.md §2 "Layers and source effects"](../../../docs/architecture.md) for how this
connects to the base `item` render pipeline (`circle-item-tree`).

## Which effect type to reach for

Circle follows the Qt Quick split — **pick based on this table before adding a new one-off
effect property to an unrelated component** (a shadow belongs to `multi_effect` or
`rectangular_shadow`, never to invented `rectangle::shadow_*` properties):

| Need | Use | Notes |
|---|---|---|
| Shadow on a plain rectangle/rounded-rect only | `rectangular_shadow` | Cheapest: no source capture, draws directly, doesn't participate in hit-testing, overflow doesn't affect layout bounds |
| Shadow/blur/mask/color-adjust on arbitrary content (text, image, whole subtree) | `multi_effect` | Uses source alpha; composes blur + shadow + color + mask in one SkSL pass |
| Qt5Compat-shaped shadow or mask API | `drop_shadow`, `opacity_mask` | Native adapters; preserve source ownership and explicitly hide its ordinary rendering if needed |
| Qt5Compat conical gradient item | `conical_gradient` | Angle/offsets/gradient and optional source-alpha mask; not a ShapePath conical fill |
| Programmable fragment effect | `shader_effect` | Local SkSL file, reactive uniforms and texture inputs; no Qt `.qsb` or custom vertex shaders |
| Glow on arbitrary source alpha | `glow` | Captures alpha, blurs+colorizes, composites original above the result |
| Glow on a rectangle only, no source item | `rectangular_glow` | Cheaper, no capture — place below the rectangle and bind geometry |
| Shadow drawn *inside* a shape using its alpha | `inner_shadow` | Composites a blurred inverse-alpha mask inside the source shape |
| A controlled, separately-owned snapshot of an item | `shader_effect_source` | Explicit `source_item`/`source_rect`/`texture_size`, `hide_source`, `recursive` feedback |
| "Just capture this subtree once and reuse the texture" | `item.layer.enabled` | Reuses the same internal `source_layer` capture as `shader_effect_source`; attach an effect via `layer.effect` (currently `multi_effect` only) |

None of these effects are automatically hidden behind their result — `source` stays visible
unless you explicitly set its `opacity = 0` (input still captures correctly), use
`shader_effect_source.hide_source`, or attach through `layer.effect`. Forgetting this is the most
common bug when wiring up a new glow/shadow/blur: you'll see two overlapping copies.

## Layer/effect semantics that differ from plain rendering

- Enabling `item.layer` captures the item's local content **and descendants** into a transparent
  texture. Root position/rotation/scale/opacity/visibility are presentation state applied to the
  *finished* texture, outside the capture — the root's opacity is applied once to the composed
  result rather than per-descendant. This deliberately differs from ordinary (non-layered)
  overlapping-children opacity behavior described in `circle-item-tree` — don't assume a layered
  item's visual output is pixel-identical to the same tree unlayered when opacity < 1 and
  children overlap.
- `source_rect == rect{}` means "use the item's width/height"; an expanded rect captures overflow
  unless the item clips it. `texture_size` is in *physical* pixels — leave components at zero to
  use the logical capture size × `gfx::context::device_pixel_ratio`.
- `live = false` freezes content after the first capture; call `schedule_update()` to force
  another one. Changing source/bounds/resolution/DPR always forces a new snapshot even when
  frozen — only *content* changes are what "frozen" suppresses.
- `recursive = true` on a `shader_effect_source` samples the *previous completed* snapshot (first
  feedback frame is transparent). Live recursive sources use a 16 ms application timer — this is
  the one effect-related feature that keeps polling even when nothing else is animating; disable
  `live`/`recursive` when a recursive source is no longer needed instead of leaving it running in
  the background.
- Attaching an effect via `layer.effect` composes against the **layer's raw texture** — the
  attached effect's own `source`/geometry/visibility/opacity are ignored for that composition;
  the layer owner's presentation applies instead. An external consumer of the layer owner
  receives the raw layer texture, not the attached effect's result.
- Keep an owning `ptr`/ownership for a `multi_effect` attached via `layer.effect` for exactly as
  long as it should stay attached — the attachment is a `tracking_ptr`-style reference, not an
  ownership transfer (see `circle-reactive-core` for the `tracking_ptr` rule this follows).

## GPU backend

Skia Ganesh/OpenGL is the default; raster is the explicit/headless fallback. Public item/effect
APIs are identical on both — write effect code without branching on backend.

- `CIRCLE_RENDERER` env var selects it before window creation: `auto` (try GL, log+fallback to
  raster on failure — the default), `opengl` (required, failure is an error not a silent
  fallback), `raster` (CPU surfaces, works with `SDL_VIDEODRIVER=dummy` for headless
  tests/CI/experiments).
- `window::renderer_name()`/`window::hardware_accelerated()` report what actually got selected.
  **Known software GL implementations (llvmpipe, softpipe, SwiftShader, ...) are not reported as
  hardware-accelerated** even though they satisfy `CIRCLE_RENDERER=opengl` — check the renderer
  name, not just whether OpenGL initialized, when a test or diagnostic needs to assert real GPU
  acceleration (`CIRCLE_REQUIRE_HARDWARE=1` does this for `circle-gpu-test`). On Emscripten the
  name comes from `WEBGL_debug_renderer_info`; a browser that withholds it yields the masked
  name (`WebKit WebGL`) and `hardware_accelerated() == false` (unconfirmed, not "software").
- Layer/effect output caches include **device identity** — switching raster↔GPU or a lost/
  recreated device invalidates snapshots even when `live == false`. If you see a frozen effect
  unexpectedly recapture, check whether the device was replaced (context loss/recovery) before
  assuming a caching bug.
- Each offscreen allocation is capped at 16384 px/dimension and 16,777,216 px total; oversized
  requests render empty rather than erroring loudly — validate effect geometry against this if a
  new effect can produce very large capture rects (e.g. large blur padding on a large source).
- Zero-argument `window::snapshot()` is the correct backend-aware frame capture for
  tests/screenshots. The explicit `snapshot(dpr, options)` overload delegates to the CPU-backed
  `scene::snapshot()` contract. Both are observational: they do not consume a pending
  presentation or emit `frame_rendered`. Use `gfx::texture::read_pixels()` for a backend-neutral
  RGBA buffer; do not read an undefined swapped-out presentation buffer directly.
- On native GPU mode, the shared `render_device` owns a hidden SDL resource window, so snapshots
  can outlive presentation windows until device shutdown. Under Emscripten there is no hidden
  resource window: the WebGL device is anchored to the sole canvas-backed window and is shut down
  before that window.
- A foreign native GL/GLES context uses `external_opengl_device` and
  `external_opengl_target`; it never goes through `CIRCLE_RENDERER` fallback. Device identity is
  part of every layer/effect cache key. Invalidate and destroy the wrapper on its construction
  thread before the host context and callback data disappear. Use `circle-external-hosting` for
  the full host-loop and shutdown contract.

## Render-loop modes (application/window)

Relevant when an effect or animation might unexpectedly keep the app rendering every frame, or
conversely when something doesn't update until the next unrelated event:

```
continuous_frames_requested()              reactive (default)
poll all queued events                     wait for event/timer deadline
advance runtime + before_frame()            drain queued events (coalesced)
redraw every window unconditionally         render windows with update_pending()
```

`runtime::request_continuous_frames()` returns a move-only RAII token. The legacy
`application::request_continuous_render()`/`release_continuous_render()` pair stores equivalent
tokens for compatibility. A leaked request pins the scheduler at paced full frame rate. The
default `manual_animation_driver` changes continuous demand automatically while animations run;
effect code should retain its own token only for work that needs frames without property changes.

The diagram above describes the native scheduler. Under Emscripten, `exec()` registers a browser
RAF callback and does not return. Every RAF polls SDL; reactive mode draws only the dirty window,
while continuous mode emits `before_frame` and redraws the sole window. Browser RAF remains the
scheduler even with `set_vsync(false)`. `quit()` cancels the loop, stops timers, and schedules a
forced runtime exit.

Keep RAF restoration immediately after SDL event polling and before `runtime::advance()`. SDL's
raster initialization can switch Emscripten to `setTimeout`; a deterministic runtime callback may
run in that same frame, so restoring RAF later lets the callback observe and preserve the wrong
scheduler.

Property changes mark the scene pending (`item::redraw()` → `scene::request_update()`, which
emits `update_requested` once per clean → pending transition), so a batch of changes coalesces
into a single render. A bare `runtime`/`scene` posts no platform event; native `application`
translates its coalesced wake notification into an SDL event so a blocking wait resumes.
`scene::render()` renders into any `render_target` (`raster_target`, `texture_target`, or the
window's internal SDL target).
`SDL_EVENT_WINDOW_EXPOSED` bypasses the dirty check and forces a `redraw()` directly — this is
why an OS-triggered repaint after being uncovered always shows correct content even if nothing
marked the window dirty.

## Foreign current-context facade

For a frame-driven foreign native GL/GLES host, prefer `embedded_view` over constructing an
`external_opengl_device` directly. `initialize_opengl(identity)` detects GLX/EGL/Win/macOS,
and `render()` queries the bound FBO, viewport, samples and stencil every frame. Offset viewports
are rejected. Logical size times DPR must match the viewport.

The default `preserve` policy saves/restores the documented framebuffer, viewport/scissor,
blend/stencil, active texture, program/VAO, pixel-store and color-mask contract (40 queries).
`host_resets` performs no preservation queries and leaves GL state unspecified. Both paths reset
Ganesh backend assumptions and submit without presenting. Views on the same owner thread/context
share one render device; context replacement creates a new generation so layer/effect caches cannot
cross devices. Use `circle-external-hosting` for plugin lifetime and input/service rules.
