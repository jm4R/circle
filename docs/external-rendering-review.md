# Review of the external rendering implementation

This is the final implementation review for
[external-rendering-implementation-plan.md](external-rendering-implementation-plan.md).
The earlier partial review has been resolved: the external host milestone is
implemented end to end.

## Verdict

The architecture is ready for the supported integration contract. An external
framework can own its event loop and native resources, drive an SDL-free Circle
runtime, deliver normalized input, forward cursor/IME services, and render the
same Circle scene/effect path into CPU memory or a host-owned OpenGL/OpenGL ES
framebuffer.

No compatibility-preserving adapter layer was added solely for the previous
internal structure, in line with the project decision that compatibility is not
a priority at this stage. The remaining limitations are explicit backend/scope
choices, not hidden missing phases.

## Findings from the partial implementation and their resolution

### Host runtime and global application dependency — resolved

A separate `runtime` now owns fonts, shortcuts, deterministic timers and a
manual animation driver. It does not initialize or quit SDL. Its public
`advance()`, timer deadline, wake signal and balanced continuous-render demand
let a foreign loop sleep and tick without `application::exec()`.

`application` derives from this runtime and adds only SDL lifecycle, event
polling and native-window scheduling. SDL ownership can also be marked
externally managed. The former global `app` dependency is gone; the current
runtime is scoped to the construction thread.

### Cross-scene polish — resolved

Polish work is queued per scene with `tracking_ptr` references. Rendering
scene A no longer drains scene B. Unattached trees retain their local pending
flags and an explicit tree polish drains work scheduled across siblings before
paint. Destruction and subtree movement are safe because stale queue entries
are tracked and filtered.

### IME preedit and candidate geometry — resolved

The normalized composition event is consumed by `text_edit`. It renders the
preedit string, selected composition range and composing caret, clears state on
commit/focus loss, and exposes the current composing state. The editor publishes
its scene-space cursor rectangle through `scene::set_text_input_area()`, which
a native host forwards to its IME.

### Host-driven snapshots — resolved

`scene::snapshot()` and `window::snapshot()` render through normal
`raster_target` or `texture_target` frame acquisition. There is no separate
top-level item traversal. Item-local layers and shader sources intentionally
remain internal source captures rather than render targets.

### Borrowed OpenGL device and FBO — resolved

The public `circle/opengl.hpp` boundary separates:

- a borrowed device/context descriptor: activation, procedure loading, validity,
  state save/restore, submit and current-context release;
- per-target FBO metadata: ID, pixel size, DPR, samples, stencil, format and
  origin.

Circle constructs Ganesh on the host context, uses it for layers/effect
intermediates, renders to FBO 0 or a nonzero host FBO, and never destroys or
presents host resources. Invalid descriptors fail explicitly. Explicit
invalidation abandons Circle-side resources after context loss.

The integration test checks nonzero-FBO output/readback, DPR, an item layer,
resize, invalidation and restoration of framebuffer, viewport, scissor, blend,
scissor-test and stencil-test state.

### Real adapter proof — resolved

`examples/external-sdl-host` deliberately does not use `application` or
`window`. SDL plays the role of an outside engine: it owns initialization,
window, GL context, event queue and swap. The adapter uses public Circle headers
to provide the context/FBO, translate events, advance the runtime, schedule
frames, update resize/DPR and forward cursor/text-input services.

The scene exercises focus, committed text and IME, popup overlay, cursor,
layer/effect intermediates, a timer and animation. The example is also a
standalone installed-package consumer.

## Verification evidence

The final local verification on 2026-09-27 covered the contract at four levels:

- the complete native debug build and **242/242** display-independent raster
  tests passed;
- the real borrowed-OpenGL test passed **29 assertions** for nonzero-FBO output,
  DPR, layers, resize, readback, state restoration and invalidation;
- Circle was installed into a fresh prefix, the adapter was configured and
  linked as a standalone package consumer, and `--smoke-test` rendered,
  presented and shut down one frame with exit code 0;
- the complete WASM debug build passed. Browser execution was unavailable
  because Chromium is not installed; it is therefore not claimed as executed.

The install rule also filters public headers to `*.hpp`, so editor/reject backup
files cannot leak into a package. A stale cached browser path is invalidated
before WASM tests are registered.

## Deliberate design deviations accepted in review

### `window` inherits `scene`

The plan originally suggested composition. Inheritance is the safer fit for the
existing reactive properties: `width`, `height`, `theme`, roots, focus and
signals keep one identity rather than becoming fragile proxy properties.
Targets remain separate, so raster buffers and textures do not pretend to be
windows or scenes.

### No separate `render_control`

The synchronous frame algorithm has one owner and one strategy. Keeping it in
`scene::render()` avoids a state-free 1:1 wrapper. Reentrancy protection,
dirty retention, begin/end/abort balancing and frame completion semantics are
still present. A future render-thread strategy can extract a controller without
changing target or item drawing contracts.

### Coalesced pending flag instead of public revisions

The implementation clears the flag before target acquisition/drawing. Failure
restores it, while any mutation during the frame re-arms it. Tests cover both
cases. A public revision counter would not add observable behavior for the
current renderer.

### Platform services are narrow virtual scene hooks

Cursor selection, text input start/stop and candidate-area updates are small
host callbacks on `scene`. They are harmless no-ops for headless scenes and do
not mix event polling, rendering or timing into a general platform interface.

### Direct host FBO instead of native texture export

The selected zero-copy result is rendering directly into the host's FBO. This
meets the integration requirement without inventing a cross-backend texture
handle, fence or layout contract. Circle's existing `gfx::texture` remains
opaque.

### Protected `gfx::context` is internal SPI

Concrete public targets are the supported extension path. Although the
`render_target` base necessarily exposes `gfx::context` to protected hooks,
external adapters are told not to create custom GPU targets with it. This keeps
the ordinary scene/input API backend-neutral while avoiding a premature second
graphics abstraction.

## Ownership and thread review

The supported lifetime is unambiguous:

1. host window/context exists;
2. Circle runtime exists;
3. borrowed device and target exist;
4. scene/items/animations/timers exist;
5. scene-side resources are destroyed;
6. target is destroyed and the device is invalidated;
7. device wrapper is destroyed;
8. host context/window and runtime are destroyed.

Runtime, scene mutation/input/rendering, and external device operations stay on
their construction thread. A host that destroys or loses its context first must
notify Circle through `invalidate()`; Circle then abandons rather than tries to
own or delete the native context.

## Remaining intentional limits

- native OpenGL/OpenGL ES, not borrowed WebGL/Vulkan/Metal/Direct3D;
- direct FBO output, not exported native Circle texture handles;
- no adoption of an existing native window by `circle::window`;
- one runtime/object graph per thread and no threaded renderer;
- host-defined GL state preservation callbacks;
- GPU/browser execution remains opt-in where CI has no display or Chromium.

These are documented in
[external-framework-integration.md](external-framework-integration.md) and do
not prevent the implemented custom-engine/Qt/Godot-style ownership model.
