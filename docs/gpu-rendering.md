# GPU Rendering

Circle renders windows, layers, source snapshots, blur intermediates, and
MultiEffect composition through **Skia Ganesh / OpenGL** by default when a
compatible context is available. The raster backend remains available for
headless tests and systems without OpenGL. Public item/effect APIs are the
same on both backends. Hardware acceleration and Qt-like API/behavior take
priority over reproducing Qt's exact blur kernel.

## Selection and Diagnostics

`CIRCLE_RENDERER` selects the backend before creating a window:

| Value | Behavior |
| --- | --- |
| `auto` (default) | Try OpenGL; log the reason and fall back to raster if initialization fails. |
| `opengl` | Require OpenGL; initialization failure is an error, not a silent fallback. |
| `raster` | Use CPU surfaces and SDL presentation. Works with `SDL_VIDEODRIVER=dummy`. |

Each window logs the Skia backend, GL renderer name, and hardware classification.
`window::renderer_name()` and `window::hardware_accelerated()` expose this
information. Known software GL implementations (including llvmpipe, softpipe,
SwiftShader, and software rasterizers) are not reported as hardware. Requiring
OpenGL alone does not guarantee a physical GPU: inspect the renderer name.

Browsers mask WebGL's `GL_RENDERER` (e.g. `WebKit WebGL`). On Emscripten Circle
enables `WEBGL_debug_renderer_info` and reports the unmasked renderer, which
Chromium provides (e.g. `ANGLE (NVIDIA Corporation, NVIDIA GeForce ...)`). When
the browser withholds it, `renderer_name()` returns the masked name and
`hardware_accelerated()` is `false`, because the hardware cannot be confirmed.

```sh
CIRCLE_RENDERER=opengl build/codex-debug/examples/experiments/circle-experiments
CIRCLE_RENDERER=raster build/codex-debug/examples/experiments/circle-experiments
```

The current implementation requests desktop OpenGL 3.3 core (3.2 on macOS),
or WebGL 2 (OpenGL ES 3.0) on Emscripten.
The repository's Skia build script enables Ganesh and OpenGL. Vulkan/Metal
presentation and native mobile contexts are not implemented. This backend
has been verified on Linux/X11 with NVIDIA GeForce RTX 3060; other platform
and driver combinations need their own integration runs.

## Frame and Resource Flow

1. SDL owns the native windows and supplies the GL function loader. Circle
   creates one shared GL context with a hidden resource window. Compatible
   presentation windows share its single `GrDirectContext`. A WebGL context
   cannot move between canvases, so on Emscripten the context is created on
   the (single) presentation window instead, and is shut down with it.
2. `begin_frame()` makes that context current on the destination window,
   restores Ganesh's external GL state assumptions, and wraps the window's
   default framebuffer in an `SkSurface`. Pending work is submitted before
   switching drawables.
3. Normal items draw through the same `SkCanvas` APIs as before. A common
   `gfx::make_surface()` factory creates GPU render targets for source layers
   and effect intermediates whenever the context has a render device.
4. Captures return immutable texture-backed `SkImage` snapshots. They are
   sampled directly by subsequent effects; there is no CPU readback between
   passes. The SkSL composition and Skia blur filters run on the GPU.
5. Presentation submits Ganesh work and calls `SDL_GL_SwapWindow`. It does not
   call `SDL_UpdateTexture`, `peekPixels`, or `readPixels`. Raster presentation
   retains the old bitmap-upload path.

Image file decoding still happens on the CPU. Skia uploads decoded images as
needed and caches GPU resources. This is distinct from uploading an entire
rendered window every frame.

`gfx::texture` is an opaque public handle retaining its backend storage and
render device; no Skia type appears in its public API. Copies share the
immutable pixels; destruction ensures the GL context is current before
releasing GPU references. On native platforms, the resource window lets a
snapshot outlive all presentation windows. Under Emscripten, the WebGL device
is anchored to the sole canvas-backed window and is shut down before that
window. Application shutdown abandons/releases devices before SDL shuts down,
so surviving handles can be destroyed safely afterwards. They cannot be
rendered or read back after device shutdown.

Layers and effect output caches include device identity. Switching between
raster and GPU or replacing a lost device invalidates their snapshots, even
when `live` is false. Native windows on the shared device can reuse source
textures without cross-context copies; Emscripten currently permits one
presentation window per page. Changing only effect uniforms does not recapture
unchanged source content.

Ganesh's resource cache budget is 128 MiB. Each explicit offscreen allocation
also retains the 16384-dimension / 16,777,216-pixel limit. These are not a hard
global VRAM cap: live snapshots, in-flight work, and driver allocations can
exceed the cache budget. GPU allocation failure does not silently move an
individual effect to the CPU.

## Borrowed native OpenGL/OpenGL ES

For the common frame-driven case, prefer `embedded_view`: it detects the
current native context, discovers the bound FBO each frame, shares the internal
Ganesh device for views on the same context, and keeps presentation in the
host. The explicit device/target API below remains the advanced path for custom
loaders, CPU/offscreen work and reactive schedulers.

An external framework can keep ownership of its GL context and framebuffer.
`external_opengl_device` builds a Ganesh device from host callbacks for
context activation, procedure lookup, validity, submission and optional paired
state save/restore. `external_opengl_target` wraps FBO 0 or a nonzero FBO with
explicit pixel dimensions, DPR, sample/stencil metadata, RGBA8 format and
top-left/bottom-left origin.

The target makes the host context current, lets the host save relevant state,
resets Ganesh's state assumptions, renders and submits, then restores host state.
It never swaps or destroys host resources. All layer and effect intermediates
come from the borrowed device, so no cross-device texture reuse occurs.

The host calls `external_opengl_device::invalidate()` before destroying or
replacing a context. Subsequent target acquisition reports unavailable and
leaves the scene pending. Destruction or move-assignment of the wrapper also
invalidates the shared internal device, preventing retained targets/cached
textures from invoking host callbacks later. Borrowed resources are
thread-affine and callback data must outlive the wrapper. Ganesh contexts are
single-owner, so the wrapper must be invalidated and destroyed on its owner
thread; destroying it elsewhere is a contract violation that terminates the
process with a diagnostic.
When the descriptor omits a renderer name, Circle queries `GL_RENDERER`; an
unavailable name is classified as unknown rather than hardware. Native texture
export and borrowed WebGL are not part of this contract; the zero-copy path is
direct rendering into the host FBO.

See [External framework integration](external-framework-integration.md) and the
[external SDL host](../examples/external-sdl-host/README.md) for callbacks,
resize/DPR updates and shutdown order.

## Resize, DPR, Vsync, and Recovery

Window geometry and input coordinates remain logical SDL units. Framebuffer
dimensions come from `SDL_GetWindowSizeInPixels`; the canvas transform and
`gfx::context::device_pixel_ratio` map to physical pixels. Layer and effect
resolutions use the same DPR, unless an explicit texture size overrides them.
Pixel-size/display-scale events request a repaint but do not overwrite the
window's logical width/height with physical pixels.

Programmatic resize is asynchronous in SDL. Normal rendering handles the
resulting events; `window::snapshot()` synchronizes a pending resize before
capturing. On native platforms, vsync uses the swap interval for GPU
presentation and SDL renderer vsync for raster presentation. Under Emscripten,
browser RAF remains the scheduler regardless of the logical `vsync` property.

When Ganesh reports abandonment or making the GL context current fails, the
next frame creates a new shared device and framebuffer wrapper. Native windows
join that new device on their next frame; Emscripten recovery is scoped to the
single canvas-backed window. Capture caches refresh by device identity. Frozen
captures lose their old GPU pixels and are regenerated from their source. If
the context cannot be recreated, rendering reports an error. Recovery is tested
with explicit device invalidation; physical driver resets and suspend/resume
still require platform-specific testing.

## Screenshots and Tests

The same binary also tests the external-GL boundary with a host-owned nonzero
FBO: output/readback, DPR, layer intermediates, resize, invalidation and
restoration of framebuffer, viewport, scissor, blend, scissor-test and
stencil-test state. A separate lifetime case retains a target/layer cache past
device-wrapper destruction and verifies that it is safely unavailable.
`window::snapshot()` captures the scene offscreen using the active backend,
avoiding reads from an undefined swapped back buffer. Call `gfx::texture::read_pixels()` explicitly for a backend-neutral RGBA
`pixel_buffer` used in CPU export. This readback is not
part of normal frame presentation.

```sh
CIRCLE_RENDERER=opengl build/codex-debug/examples/experiments/circle-experiments \
    --snapshot /tmp/circle-gpu.png
CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy \
    build/codex-debug/examples/experiments/circle-experiments \
    --snapshot /tmp/circle-raster.png

CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy build/codex-debug/test/circle-test
CIRCLE_RENDERER=opengl CIRCLE_REQUIRE_HARDWARE=1 \
    build/codex-debug/test/circle-gpu-test
```

`circle-gpu-test` is a separate display-dependent integration target. It checks
texture-backed output, effects and text, shared captures, zero full-frame
uploads, stable-cache allocations, multiple windows, resize, logical/pixel
event separation, DPR 2 captures, device replacement, and snapshot lifetime.
`CIRCLE_REQUIRE_HARDWARE=1` makes this test reject software GL. For CTest
registration, configure `-DCIRCLE_GPU_TEST=ON`; otherwise ordinary tests remain
headless. CTest runs from the build's `test` directory.

The integration test also prints a synchronized 120-frame animated
blur+shadow benchmark on a 512x512 surface, after warm-up, using the same scene
on both backends. Presentation and export are excluded. An initial RTX 3060
run measured approximately 0.30 ms/frame on GPU versus 11.12 ms/frame on raster.
This is a workload-specific result, not a guarantee for whole applications.

## References

- [Skia GPU surface/context contract](https://skia.org/docs/user/api/skcanvas_creation/)
- [SDL GL context and compatible windows](https://wiki.libsdl.org/SDL3/SDL_GL_MakeCurrent)
- [SDL physical framebuffer dimensions](https://wiki.libsdl.org/SDL3/SDL_GetWindowSizeInPixels)
- [Effects API and semantics](effects.md)
