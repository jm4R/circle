# External rendering and scene-host separation plan

**Overall status: 🟡 partially implemented.**

The completed milestone is windowless scene rendering into owned or borrowed
CPU memory and Circle-owned GPU textures. A host can observe invalidation and
schedule static/reactive raster frames and inject platform-neutral input. The
full external-framework milestone is **not complete**: a supported host
animation/timer clock, borrowed OpenGL/FBO integration, complete IME preedit,
and a real framework adapter are still missing.

| Phase | Status | Current result |
| --- | --- | --- |
| 0. Characterization | 🟡 Partial | Broad coverage exists; exhaustive SDL/API inventory and full matrix do not |
| 1. Render-target boundary | 🟡 Partial | Target lifecycle exists; `gfx::context` is still backend-shaped |
| 2. Scene extraction | 🟡 Partial | Windowless `scene` works; polish remains global |
| 3. Frame control | 🟡 Partial/deviation | Algorithm is in `scene`; no separate `render_control` |
| 4. Raster/texture targets | ✅ Feature complete | CPU offscreen is supported; GPU target is Circle-owned only |
| 5. Platform-neutral input | ✅ Core complete | Native-free events and scene routing work; built-in IME preedit UI remains |
| 6. Host-driven loop | 🟡 Static raster only | Host can schedule raster frames; animations/timers are incomplete |
| 7. Borrowed OpenGL/FBO | ⬜ Not started | No public foreign-device or FBO contract |
| 8. Real host adapter | ⬜ Not started | No Qt/Godot/custom-engine integration example |

The detailed item-by-item audit is in Section 8. Deliberate design deviations are
recorded in
[external-rendering-review.md](external-rendering-review.md). The currently
usable embedding path and its limitations are documented in
[external-framework-integration.md](external-framework-integration.md).

This document describes how to separate Circle's retained item scene from an
SDL window so the same scene can render into an owned window, a CPU framebuffer,
a texture, or a render target supplied by another engine. It also covers the
related input and frame-scheduling work needed for an interactive integration
with hosts such as Qt or Godot.

The plan is intentionally incremental. Every phase must leave the existing
native and Emscripten SDL window APIs usable, keep the raster test suite
passing, and keep the browser smoke tests passing. GPU and foreign-engine
support build on the same contracts instead of introducing a second item
render path.

## 1. Goals

1. Render a Circle item scene without creating a native SDL window.
2. Make frame invalidation observable by an application-controlled render loop.
3. Render through the existing raster and Ganesh/OpenGL or WebGL paths without
   branching in item or effect implementations.
4. Allow a host to provide a compatible graphics device/context and a concrete
   framebuffer or texture.
5. Accept platform-neutral pointer, keyboard, wheel, and text-input events.
6. Preserve the current `window` experience for ordinary Circle applications.
7. Preserve layer/effect cache correctness across targets, DPR changes, and
   graphics-device replacement.
8. Keep resource ownership explicit, especially for borrowed native resources.

The first useful milestone is offscreen raster rendering. The final milestone
covered here is an interactive, application-driven native OpenGL/OpenGL ES
integration. Other GPU APIs can follow the same split later.

## 2. Non-goals

- Do not replace Skia or create a second drawing API for items.
- Do not turn every backend detail into a public virtual interface.
- Do not require items to know whether their output is onscreen or offscreen.
- Do not make `framebuffer`, `window`, and `graphics_device` subclasses of one
  broad `paint_device` type.
- Do not add Vulkan, Metal, Direct3D, or multithreaded scene rendering in the
  first implementation.
- Do not promise zero-copy sharing between unrelated GPU devices or contexts.
- Do not make Circle own a foreign engine's event loop, graphics device, target,
  swapchain, or native window.
- Do not redesign accessibility, drag and drop, or the entire application
  lifetime model as part of the first offscreen-rendering milestone.
- Do not adopt a foreign WebGL context or canvas in the first external GPU
  implementation; Phase 7 targets native OpenGL/OpenGL ES first.

## 3. Architectural decisions

### 3.1 Separate five roles

The implementation must keep these concepts distinct:

| Role | Responsibility | Initial Circle type |
| --- | --- | --- |
| Scene host | Item tree, overlay, theme, focus, input routing, invalidation | `scene` |
| Frame control | Polish, acquire target, clear, render, submit, dirty bookkeeping | `render_control` |
| Graphics device | Compatible resource universe and backend context | existing `gfx::render_device`, evolved |
| Render target | Destination and per-frame surface metadata | `render_target` |
| Platform adapter | SDL/Qt/Godot event translation and platform services | e.g. `sdl_input_adapter` |

The central distinction is:

```text
graphics device: with which context/backend are resources created?
render target:   where do this frame's pixels go?
```

One OpenGL graphics device can render to an SDL default framebuffer, several
offscreen textures, and a foreign engine's FBO. Conversely, a target is usable
only with a compatible device. This is a logical separation, not a promise that
every device is lifetime-independent from every target: the current WebGL
device is anchored to the sole browser canvas and must be shut down before that
canvas is destroyed.

### 3.2 Prefer composition in `window`

`window` should remain the high-level convenience API, but it should compose the
new parts rather than become their common base:

```text
window
├── scene
├── render_control
├── sdl_window_target
├── sdl_input_adapter
└── SDL-specific screen, cursor, text-input, and visibility services
```

An internal SDL target may implement `render_target`. The public `window` may
forward target diagnostics and rendering operations, but it should not imply
that a CPU buffer or texture also has focus, a theme, popups, or input methods.

### 3.3 Use `render_target`, not `paint_device`

`paint_device` suggests an immediate-mode painter destination. Circle renders a
retained scene with frame lifecycle, offscreen effects, device-specific caches,
and optional presentation. `render_target` describes that contract more
accurately and matches the distinction made by Qt Quick.

Qt's relevant model is `QQuickWindow` as the logical scene host,
`QQuickRenderControl` as the application-driven frame controller,
`QQuickRenderTarget` as the destination, and `QQuickGraphicsDevice` as the
foreign/native device wrapper. `QPaintDevice` is primarily the destination for
the separate `QPainter` system.

References:

- <https://doc.qt.io/qt-6/qquickrendercontrol.html>
- <https://doc.qt.io/qt-6/qquickrendertarget.html>
- <https://doc.qt.io/qt-6/qquickgraphicsdevice.html>
- <https://doc.qt.io/qt-6/qpaintdevice.html>

### 3.4 Keep one item render path

`item::render(gfx::context&)`, `render_content()`, `render_source()`, and
`draw()` remain the only recursive drawing path. A target supplies a valid frame
context; it does not ask items to use a target-specific API.

Layer semantics, non-layered opacity, clipping, transforms, and source capture
must remain identical on every target. Backend-specific decisions belong below
`gfx::context` and `gfx::make_surface()`.

## 4. Current state and extraction boundaries

The current implementation already proves that item drawing is not inherently
window-bound:

- unit tests construct a raster `SkSurface`, populate `gfx::context`, and call
  `item::render()` directly;
- effects allocate compatible intermediates through `gfx::make_surface()`;
- `gfx::texture` already hides the underlying `SkImage` and retains device
  identity;
- `window::snapshot()` already captures a scene through an offscreen surface.

The coupling that must be removed is elsewhere:

1. A root item's invalidation terminates in `window::request_update()`.
2. `window_content_item` stores a concrete `window&`.
3. `window` owns scene state, input-routing state, the render context, and SDL
   presentation in one class.
4. Controls resolve theme, focus, overlay geometry, cursor, and text input
   through `item::window()`.
5. Public events and pointer handlers expose SDL key and modifier types, while
   many controls inspect raw `SDL_Event` fields.
6. On native platforms `application::exec()` owns the blocking SDL event loop.
   Under Emscripten it registers a browser-owned RAF callback, polls SDL from
   that callback, and does not return. Both paths render only objects in the
   `windows_` collection.
7. On native platforms `gfx::render_device` owns a hidden SDL resource window
   and GL context. Under Emscripten it owns a WebGL context anchored to the sole
   presentation window/canvas. Both paths currently target framebuffer 0 for
   SDL presentation.
8. The polish worklist is process-wide rather than scene-owned.

`object::window_` and `object::set_window()` appear separate from the item
parent-chain lookup and currently have no active callers. They must not become
the foundation of the new design; remove or repurpose them only after a focused
usage and compatibility audit.

## 5. Target architecture

```text
property/item mutation
        |
        v
scene::request_update()
        |
        +---- update_requested signal ----> SDL application / Qt / Godot
                                              schedules a host frame
                                                      |
                                                      v
                                      render_control::render(scene, target)
                                                      |
                          +---------------------------+------------------+
                          |                           |                  |
                    scene polish              target begin        clear/render
                                                                       |
                                                                       v
                                                           target end/submit

Input travels independently:

SDL_Event / QEvent / Godot InputEvent
        |
        v
platform input adapter
        |
        v
Circle pointer/key/text event
        |
        v
scene input router -> item / pointer handlers / focus item
```

Render scheduling and input delivery must not require the same platform object.
For example, a Qt event adapter can feed a Circle scene that renders into an
OpenGL texture rather than directly into a Qt native window.

## 6. Detailed contracts

### 6.1 `scene`

`scene` is the logical host of an item tree. It owns or coordinates:

- logical `width` and `height`;
- `theme`, defaulting to `light_theme()`;
- a private root with `content_item` and `overlay` children;
- active focus;
- hovered item, item mouse grab, passive pointer grabs, and exclusive pointer
  grab;
- dirty/update revision state;
- scene-local polish scheduling;
- optional platform services for cursor and text-input control.

The root item stores a non-owning association with its `scene`; descendants find
the scene through their parent chain, just as they currently find a window.
Moving a subtree between scenes must:

1. invalidate the old scene and the new scene;
2. update theme-dependent geometry from the destination scene;
3. release focus, hover, and grabs held by the old scene where applicable;
4. invalidate device-dependent capture state on the next render when the target
   device differs;
5. preserve the current `ptr`/`tracking_ptr` ownership rules.

Proposed observable state:

```cpp
class scene
{
public:
    property<unit> width;
    property<unit> height;
    property<circle::theme> theme{light_theme()};
    ptr<scene_content_item> content_item;
    ptr<scene_content_item> overlay;

    signal<> update_requested;

    bool dirty() const;
    std::uint64_t update_revision() const;
    item_ptr active_focus_item() const;

    void request_update();
    void send_pointer_event(pointer_event&);
    void send_key_event(key_event&);
    void send_text_input(text_input_event&);
};
```

This is an illustrative shape, not a frozen header.

#### Dirty-state contract

A single boolean is insufficient if a property changes during polish or render.
Use monotonically increasing revisions:

1. `request_update()` increments `update_revision_`.
2. `update_requested` is emitted when the scene transitions from fully rendered
   to pending; repeated mutations coalesce.
3. `render_control` records the revision it is about to render.
4. Only a successfully completed frame records that revision as rendered.
5. If the revision changes during the frame, the scene remains dirty and the
   host receives or retains another update request.
6. A failed `begin_frame()` never consumes the update.

This preserves reactive rendering without losing changes caused by lazy image
loading, polish, bindings, or callbacks during a frame.

#### Theme and overlay contract

Theme and overlay belong to `scene`, not `render_target`:

- each scene has an independent theme;
- moving a subtree triggers the existing recursive theme notification;
- popups attach to `scene::overlay`;
- popup constraints use scene logical bounds;
- overlay continues to render last and hit-test first;
- changing targets does not change popup/focus state.

#### Focus and platform services

Focus ownership belongs to the scene. Cursor shape and native text-input
activation require the host platform, so expose an optional narrow service:

```cpp
class platform_input_services
{
public:
    virtual ~platform_input_services() = default;
    virtual void set_cursor(cursor_shape) = 0;
    virtual void start_text_input() = 0;
    virtual void stop_text_input() = 0;
};
```

An offscreen scene without services must remain valid: focus and caret state
still update, while native cursor/text-input requests become harmless no-ops.
Do not place rendering, timing, or event polling on this interface.

### 6.2 Item-to-scene association

Add `item::scene()` and a scene-root item that terminates parent-chain lookup.
Migrate internal uses in this order:

1. invalidation and polish scheduling;
2. theme lookup;
3. focus;
4. popup overlay and scene bounds;
5. cursor and text input;
6. checks that currently use `window() != nullptr` as shorthand for being in an
   active scene.

Keep `item::window()` temporarily for source compatibility. It may return the
native Circle window associated with the scene, or `nullptr` for an offscreen or
foreign-hosted scene. No core control may depend on it after migration.

Rename coordinate terminology from `device/window` to `scene` where practical:

- add `map_to_scene()` as the canonical spelling;
- retain `map_to_window()` as a forwarding compatibility helper;
- keep the transform math unchanged;
- document that target pixels are obtained by applying the target's DPR after
  scene-coordinate mapping.

### 6.3 Scene-local polish

Replace the process-wide polish worklist with scene-scoped scheduling.

Required behavior:

- attached items enqueue in their owning scene;
- unattached items retain their `polish_needed_` flag and are handled by an
  explicit `polish_tree()` traversal;
- a children-first scene traversal happens before rendering;
- work scheduled across siblings during traversal drains before painting;
- work for scene A is never drained merely because scene B renders;
- moving or destroying an item safely removes or invalidates queued entries;
- the existing iteration limit remains as a loop-safety mechanism;
- `ensure_polished()` remains a synchronous escape hatch and compacts children
  first.

Use `tracking_ptr<item>` in queues; a scene must not acquire ownership of items
merely because they requested polish.

### 6.4 `render_target` and `render_frame`

`render_target` represents a destination capable of producing a valid frame.
It must describe:

- logical size;
- physical pixel size;
- device pixel ratio;
- color format and alpha behavior;
- surface origin where relevant;
- graphics-device identity;
- whether the target is currently renderable;
- per-frame acquire and finish behavior.

Illustrative internal API:

```cpp
class render_target
{
public:
    virtual ~render_target() = default;
    virtual frame_info info() const = 0;
    virtual std::optional<render_frame> begin_frame() = 0;
    virtual void end_frame(render_frame&, frame_completion) = 0;
};
```

`render_frame` should be move-only and scoped. It carries the internal
`gfx::context` plus any lifetime guard needed to keep the canvas/surface and
current native context valid until `end_frame()`.

Contract details:

1. Only one active frame per target in the initial implementation.
2. `begin_frame()` may return no frame for minimized, zero-sized, lost, or
   temporarily unavailable targets.
3. Failure leaves the scene dirty.
4. The canvas starts with a known save count, matrix, and logical-to-physical
   scale.
5. DPR must be finite and positive; logical and pixel dimensions must be
   internally consistent.
6. `end_frame()` submits Circle work. An SDL window target also presents; an
   external target normally does not swap or present the host's frame.
7. Destruction with an active frame is a programming error; use RAII cleanup to
   prevent leaked current-context state during exceptions.
8. Logical device/target separation does not erase platform lifetime
   constraints. In particular, a canvas-anchored WebGL target must outlive the
   device anchored to it.
9. Borrowed native targets never take ownership of host resources.
10. Resizing replaces target surfaces without changing scene identity.
11. Clear/load policy is explicit. The default Circle window clears to the scene
    theme background; texture and foreign targets may request transparent clear
    or preservation.

Initial implementations:

- `raster_target`: owned pixels or caller-provided writable memory;
- `texture_target`: Circle-owned offscreen surface producing `gfx::texture`;
- `sdl_window_target`: current native SDL/OpenGL or raster path and current
  Emscripten SDL/WebGL or browser-raster path;
- `external_gl_target`: borrowed OpenGL FBO/texture metadata.

Avoid putting SDL handles, OpenGL IDs, or Skia objects in the backend-neutral
base header. Backend-specific factories may live in explicit headers such as
`circle/gfx/opengl.hpp`.

### 6.5 `gfx::render_device`

Keep the existing type's core role but separate device ownership from target
ownership.

The evolved device must provide:

- stable identity for layer/effect cache keys;
- creation of compatible offscreen `SkSurface` objects;
- activation or validation before GPU work;
- backend-state reset before Circle drawing;
- submission with optional synchronization;
- lost/abandoned detection;
- an explicit generation or replacement identity;
- safe release of resources while the required native context is current;
- renderer diagnostics without guessing: hardware acceleration may be
  confirmed, disproved, or unknown when the platform masks renderer
  information.

Support three construction modes:

1. **Owned native SDL/OpenGL device** — the current native behavior, including
   the hidden resource window and recovery managed by Circle.
2. **Owned SDL/WebGL device** — Circle owns the WebGL context, but the device is
   anchored to the sole browser presentation window/canvas and is shut down
   before that canvas.
3. **Borrowed external OpenGL device** — the host owns a native OpenGL/OpenGL ES
   context/device lifetime and supplies the activation and procedure-loading
   contract.

The borrowed mode needs an explicit descriptor. Its exact public spelling
should be finalized with a prototype, but it must cover at least:

- `make_current` callback or a documented guarantee that the host keeps the
  context current;
- OpenGL procedure lookup;
- stable identity/lifetime token;
- state-reset boundary;
- submit/flush policy;
- context-lost query or invalidation notification;
- ownership flags that prevent Circle from destroying native objects.

Do not silently fall back to CPU when an external GPU target was requested.
Return a clear failure and leave the scene dirty.

#### External OpenGL target metadata

Do not repeat the current framebuffer-0 assumptions. Require or derive:

- FBO ID;
- pixel width and height;
- logical width and height or DPR;
- internal color format;
- sample count;
- stencil bits;
- top-left versus bottom-left origin;
- color space where supported;
- whether Circle may clear the color attachment;
- whether Circle must restore the previously bound framebuffer/state.

Start with a conservative RGBA8, single-sample target if needed, but reject
unsupported combinations explicitly instead of rendering with guessed metadata.

### 6.6 `render_control`

`render_control` owns the algorithm for one scene frame, not the application's
main loop.

Illustrative API:

```cpp
class render_control
{
public:
    explicit render_control(scene&);

    render_result render(render_target&, render_options = {});
    render_result render_if_needed(render_target&, render_options = {});

    signal<const frame_info&> frame_rendered;
};
```

Frame sequence:

```text
reject recursive render of the same scene/control
capture scene update revision
synchronize scene size/DPR inputs
polish scene children-first and drain its polish queue
target.begin_frame()
validate frame/device compatibility
set clear/load policy and clear if requested
render private scene root
target.end_frame()
record rendered revision only after success
emit frame_rendered
retain dirty state if a newer revision exists
```

Important rules:

- `render()` forces an attempt even when clean; `render_if_needed()` coalesces
  reactive updates.
- The target, not the scene, owns resize synchronization with its native
  drawable.
- Scene logical size can follow the target by explicit binding in `window`, but
  `render_control` must not silently rewrite arbitrary scene properties.
- A scene cannot be rendered recursively or concurrently in the first version.
- Rendering the same scene sequentially to different compatible targets is
  allowed; target/device changes naturally invalidate device-keyed caches.
- Exceptions or target failures must restore canvas/context state and keep the
  scene pending.
- `frame_rendered` means rendering and target submission completed. For an SDL
  target it also means presentation occurred; document the distinction for
  foreign targets that do not own presentation.

### 6.7 Snapshot and offscreen capture

Route top-level snapshots through the same scene/render-control machinery rather
than maintaining a second top-level traversal.

- `window::snapshot()` keeps its current behavior and return type.
- A general scene snapshot renders into a `texture_target` on the selected
  device.
- CPU export remains the explicit `gfx::texture::read_pixels()` path.
- Do not read an already swapped default framebuffer.
- Item-local `shader_effect_source` and `item.layer` continue using
  `render_source()` and `gfx::make_surface()`; they are not replaced by
  `render_target`.
- Snapshot rendering must use the same DPR, background/transparent policy, and
  scene revisions as documented by its API.

### 6.8 Platform-neutral input

Split native event acquisition from scene routing.

The core event model should contain no SDL types. Introduce focused event types:

- `pointer_event`: event kind, pointer ID/type, scene position, button change,
  pressed buttons, modifiers, pressure, timestamp;
- `wheel_event`: scene position, pixel delta where available, angle/step delta,
  modifiers, phase if supported;
- `key_event`: logical key, physical/native scan identity where needed,
  modifiers, auto-repeat, accepted state;
- `text_input_event`: committed UTF-8 text;
- `input_method_event`: owned UTF-8 composition text and its selected range.

Input routing moves from `window` into `scene`:

- hit-testing and hover transitions;
- item mouse grab;
- pointer-handler candidate collection;
- passive and exclusive grab arbitration;
- wheel bubbling;
- key bubbling from the focus item;
- focus changes and cleanup when targets are destroyed or detached;
- cursor-shape requests through optional platform services.

The SDL adapter is responsible only for:

- filtering events by SDL window ID;
- translating SDL coordinates, buttons, keys, modifiers, repeat state, wheel
  units, text, and timestamps;
- translating window resize/expose/display-scale events into target/scene
  operations;
- invoking SDL cursor and text-input APIs through platform services.

Qt and Godot integrations can then implement the same translation without
constructing fake `SDL_Event` objects.

#### Key and modifier compatibility

Do not replace SDL key constants ad hoc. First inventory public APIs, shortcuts,
tests, and examples that expose `SDL_Keycode`, `SDL_Scancode`, or `SDL_Keymod`.
Define Circle enums with stable semantics and keep explicit conversion helpers in
the SDL adapter. If a staged migration is necessary, retain deprecated SDL-based
overloads until the native-free API covers current behavior.

#### Pointer-coordinate contract

All normalized pointer positions are in logical scene coordinates. Items use
`map_to_local()` for local positions and deltas. This migration should also fix
the known `flickable` drag/wheel transform inconsistency instead of copying its
raw-device-coordinate pattern into the new router.

### 6.9 Application loop and animations

`render_control` reports and executes frames; it does not own the main loop.

For the existing native SDL application:

- `application::exec()` continues to wait/poll SDL events;
- the SDL adapter routes events to each associated scene;
- reactive mode calls each window's `render_if_needed()` façade;
- continuous mode emits `before_frame` and redraws every window while
  preserving the reference-counted request/release contract;
- native swap interval or SDL renderer presentation provides pacing where
  available.

For the existing Emscripten SDL application, `application::exec()` registers a
browser RAF callback and does not return:

- every RAF callback polls SDL events;
- reactive mode renders only the dirty window, although the callback itself
  still runs once per RAF;
- continuous mode emits `before_frame` and redraws the sole window;
- `set_vsync()` does not switch away from RAF scheduling;
- `quit()` cancels the browser loop, stops timers, and schedules a forced
  runtime exit.

This browser adapter is a useful precedent for splitting "one frame" from
"who schedules it", but it is not the public host-driven API proposed below.
An embedding host must not inherit Emscripten's non-returning `exec()` or
forced-runtime-exit lifecycle.

Frame pacing belongs to the host or presentation scheduler, not the scene:
native SDL uses swap interval or SDL renderer presentation, Emscripten uses
browser RAF, and an external host decides when to render and present.

For an external host:

- connect `scene::update_requested` to the host's redraw scheduling API;
- invoke `render_control::render_if_needed()` from the host render callback;
- provide a manual/host-driven animation clock;
- never call `application::exec()` inside Qt or Godot's main loop.

Add a supported manual animation-driver path before claiming full interactive
external integration. The host must be able to advance animations using its
frame delta and learn when continuous frames are requested. Every request must
remain paired with a release; use RAII or a counted token rather than a bare
boolean.

The initial raster-rendering milestone may still require a Circle `application`
for fonts and timers, but this limitation must be documented and removed before
the final external-host milestone. Font lookup should ultimately be a service
available to the scene/render environment rather than an incidental reason to
own the SDL event loop.

## 7. Public API and compatibility strategy

### 7.1 Existing `window` API

Preserve source compatibility where reasonably possible:

- existing construction, `show()`, `snapshot()`, renderer diagnostics, and
  `frame_rendered` continue to work;
- native blocking-loop behavior and Emscripten RAF/quit behavior continue to
  work;
- existing `width`, `height`, `theme`, `content_item`, and `overlay` names remain
  available while their implementation delegates to the contained scene;
- add an accessor with an unambiguous name such as `window::content_scene()`;
- retain `window::request_update()` as a forwarding helper;
- keep SDL details private to the SDL target and adapter.

Before using reference data members or proxy properties to preserve field syntax,
prototype their binding, construction, and ABI behavior. If exact field
compatibility makes the implementation fragile, document a deliberate major API
migration rather than hiding two independent copies of scene state.

### 7.2 `gfx::context`

Treat `gfx::context` as the internal frame/draw context, not the public external
integration contract. Its raw `SkCanvas*`, `SkSurface*`, SDL renderer/texture
pointers, opacity, DPR, and device handle currently mix several layers.

Refactor it gradually:

- item drawing needs canvas, effective opacity, DPR, and compatible device;
- SDL upload/presentation data belongs to `sdl_window_target`;
- target surface lifetime belongs to `render_frame`;
- clear color belongs to render options/scene background, not a reusable device;
- backend-native state belongs in backend-specific target/device objects.

Do not require foreign hosts to construct a partially valid `gfx::context` by
hand.

### 7.3 Experimental native APIs

Mark the first foreign OpenGL factory experimental. Native integration contracts
are difficult to change once exposed. Keep backend-neutral headers free of GL
and SDL includes, and place native descriptors behind explicit headers.

Document:

- ownership of every pointer/handle;
- required calling thread;
- current-context requirements;
- permitted target changes between frames;
- state reset/restoration;
- device-loss notification;
- shutdown order.

## 8. Implementation phases and current status

Status markers used below:

- ✅ **Done** — implemented and covered sufficiently to use.
- 🟡 **Partial** — useful implementation exists, but the planned contract or
  verification is incomplete.
- ⬜ **Not done** — no supported implementation exists.
- ↪️ **Deliberate deviation** — the implementation chose a different design;
  see [the implementation review](external-rendering-review.md).

This status describes the repository as it exists now. Passing the native test
suite or having a GPU-backed `texture_target` does not by itself mean that a
foreign event loop or graphics device is supported.

### Phase 0 — Characterization and terminology — 🟡 Partial

- 🟡 Baseline tests cover rendering, clipping, transforms, opacity, effects,
  DPR, themes, popups, focus, dirty coalescing, and the native/browser paths,
  but the complete cross-target matrix from Section 9 is not present.
- ✅ Regressions cover mutations during polish/render and ensure a newer update
  is not silently consumed.
- 🟡 The remaining raw `SDL_Event` dependency is documented and easy to
  inventory with `ev.sdl->` searches, but there is no checked-in, exhaustive
  API inventory to drive Phase 5.
- ↪️ Final implemented names are `scene` and `render_target`.
  `render_control`, `render_frame`, and `frame_info` were deliberately not
  introduced because there is only one frame algorithm today.
- ✅ Architecture diagrams show scene, target, window, and item ownership.
- ✅ The Emscripten baseline is documented: browser RAF scheduling, one-window
  limit, WebGL/raster behavior, smoke coverage, and quit semantics.

**Exit status:** sufficient for the implemented offscreen milestone, incomplete
for the SDL-free input migration and full target matrix.

### Phase 1 — Internal render-target boundary — 🟡 Partial

- 🟡 `render_target` exists as a public virtual interface. The planned
  `render_frame` and `frame_info` value types do not exist.
- ✅ SDL window begin-frame, resize, flush, and presentation are behind the
  private `window::sdl_target`.
- ⬜ SDL renderer/texture fields and backend state still live in
  `gfx::context`; the item-facing context has not been reduced to only canvas,
  opacity, DPR, and compatible device identity.
- ✅ `window::redraw()` and reactive rendering use the target boundary through
  `scene::render()`.
- ✅ Existing owned SDL/OpenGL/WebGL device lifetime, recovery, diagnostics,
  and raster fallback behavior were preserved.
- ✅ A successful `begin_frame()` is balanced by `end_frame()` or
  `abort_frame()`. Exceptions leave the scene pending.
- ✅ Reentrant rendering remains blocked through `frame_rendered`, and failed
  forced renders of clean scenes emit a new update transition.

**Remaining verification:** minimized native windows, browser smoke tests in an
environment with Chromium, and explicit assertions that no new readback/upload
was introduced.

**Exit status:** the useful target boundary exists, but `gfx::context` cleanup
and the planned frame metadata/lifetime object remain open.

### Phase 2 — Extract `scene` — 🟡 Partial with deliberate deviations

- ✅ `scene` and `scene_content_item` exist.
- ✅ Logical size, theme, content/overlay roots, focus, hover, item grab, and
  pointer-handler grab routing moved into `scene`.
- ✅ `item::scene()` exists and invalidation terminates in
  `scene::request_update()`.
- ↪️ Dirty tracking uses a coalesced boolean instead of revision counters.
  Tests cover updates during rendering and target failure.
- ⬜ The polish work queue remains process-global rather than scene-local.
- ✅ Controls resolve theme, overlay, focus, cursor, and text input through
  scene services instead of requiring a concrete `window`.
- ↪️ `window` derives from `scene` rather than composing it.
  `item::window()` remains a façade for window-backed scenes, but exact legacy
  virtual-dispatch compatibility is not a goal.
- ✅ Moving, detaching, or destroying a subtree clears old-scene focus, hover,
  item grab, and pointer-handler grab state.
- ✅ Tests cover independent scenes/themes, popups, focus, cross-scene moves,
  cleanup, dirty preservation, and unattached polish behavior.
- ⬜ There is no test proving that one scene cannot drain another scene's
  pending polish, because the queue is intentionally still global.

**Exit status:** a usable windowless scene exists. Scene-local polish isolation
is still deferred.

### Phase 3 — Extract `render_control` — 🟡 Partial with deliberate deviation

- ↪️ The polish/clear/render/finish algorithm lives directly in
  `scene::render()` instead of a separate 1:1 `render_control` object.
- ✅ Forced and dirty-only entry points exist as `render()` and
  `render_if_needed()`.
- ✅ Reentrancy protection and `render_result` reporting exist.
- ✅ `frame_rendered` is emitted by `scene` after target completion and remains
  available on `window` through inheritance.
- ⬜ `window::snapshot()` still follows its separate
  `shader_effect_source` capture path rather than the top-level scene/target
  algorithm.
- ✅ `application` renders through the `window` façade, which delegates to the
  scene algorithm.
- ✅ Native blocking and Emscripten RAF schedulers were preserved.
- ✅ Tests cover clean skip, forced render, target failure, mid-frame updates,
  recursion, abort-on-exception, and post-frame reentrancy.

**Exit status:** the frame behavior is implemented, but the planned controller
type and unified snapshot path are not.

### Phase 4 — Public raster and texture targets — ✅ Feature complete, 🟡 verification partial

- ✅ Owned `raster_target`.
- ✅ Borrowed-memory `raster_target` with explicit pixel dimensions,
  row-bytes, fixed premultiplied RGBA8888 format, DPR, and caller-owned
  lifetime.
- ✅ Circle-owned GPU `texture_target` returning `gfx::texture`.
- ✅ Theme, transparent, and preserve background policies.
- ✅ Headless offscreen example that creates no presentation window.
- ✅ Exact logical bounds are retained at non-integral DPR.
- ✅ Tests cover owned/borrowed raster memory, row padding, invalid
  descriptors, DPR, resize, dirty behavior, and allocation limits.
- ✅ The opt-in GPU test covers a scene with an effect rendered to
  `texture_target` and resized at DPR 2.
- 🟡 The complete Section 9 matrix is not run for every primitive, text case, effect,
  target, and backend combination.
- 🟡 `texture_target` is useful inside Circle and for readback, but is not an
  external texture-sharing API.

**Exit status:** supported CPU offscreen rendering is complete. Circle-owned GPU
offscreen rendering is complete; foreign GPU interoperability is not.

### Phase 5 — Platform-neutral input and scene routing — ✅ Core complete

- ✅ Native-free pointer, wheel, key, modifier, committed-text, and composition
  event types are implemented; string payloads own their data.
- ✅ Hit testing, hover, item grabs, pointer-handler arbitration, wheel/key
  bubbling, focus, and shortcuts are routed by `scene`.
- ✅ `sdl_input_adapter` owns SDL translation; native `window` lifecycle
  handling remains SDL-specific by design.
- ✅ Controls and pointer handlers consume Circle events and no longer inspect
  raw `SDL_Event` fields or SDL's global modifier state.
- ✅ Shortcuts are scene-owned and receive neutral `key_event` values.
- ✅ Host-facing `send_pointer_event`, `send_wheel_event`,
  `send_key_event`, `send_text_input_event`, and
  `send_input_method_event` entry points exist.
- ✅ Flickable maps drag positions and wheel deltas through local transforms.
- ✅ Tests cover direct neutral routing, owned text payloads, touch-coordinate
  scaling, SDL adapter translation, and existing control/window behavior.
- 🟡 Composition reaches the focused item, but built-in `text_edit` does not
  yet display preedit text or publish an IME candidate rectangle.

**Exit status:** the core event model and scene input API are native-free. A
Qt/Godot adapter can translate directly without constructing SDL events; full
IME user experience remains follow-up work.

### Phase 6 — Host-driven frame and animation integration — 🟡 Static raster path only

- 🟡 The supported no-`exec()` raster path is documented in
  [the external framework guide](external-framework-integration.md). The host
  can observe `update_requested` and call `render_if_needed()`.
- 🟡 A custom `animation_driver` subclass can expose protected `advance()`,
  but there is no ready public manual/host animation driver.
- ⬜ Continuous-frame demand is not exposed as a host-facing balanced token or
  signal.
- ⬜ `timer` and recursive live sources still wake the SDL event queue and
  require Circle event dispatch.
- ⬜ Font lookup and other runtime services still require the global
  `application`.
- 🟡 Emscripten has a distinct RAF scheduler, but its single-frame processing
  core is private and not reusable by an embedding host.
- ⬜ The planned deterministic host-clock, continuous-demand, idle, and
  animated-scene tests do not exist.

**Exit status:** a foreign loop can drive a static/reactive raster scene, but
cannot yet fully drive animated controls, timers, or live recursive sources.

### Phase 7 — External native OpenGL/OpenGL ES integration — ⬜ Not started

- ⬜ Owned SDL device construction is not split from adoption of a borrowed
  external device.
- ⬜ There is no external GL device descriptor or factory.
- ⬜ There is no external FBO/texture target with explicit metadata.
- ⬜ There is no host-context activation, procedure loading, state
  reset/restoration, submit policy, or invalidation contract.
- ⬜ Effects and layers cannot allocate intermediates on a host-supplied Ganesh
  device through the public API.
- ⬜ There is no foreign-texture sampling example or external GL test suite.
- ⬜ Device-loss and every borrowed-resource shutdown order are untested.

`texture_target` does not satisfy this phase: it owns a surface on Circle's
private `gfx::render_device`, and `gfx::texture` exposes no native GL handle.

**Exit status:** a host-owned OpenGL context/FBO cannot currently be integrated
through a supported public API.

### Phase 8 — External adapter example and stabilization — ⬜ Not started

- ⬜ No Qt, Godot, or other real host adapter has been selected.
- ⬜ No host-native event translation exists.
- ⬜ No real host drives Circle's animation clock.
- ⬜ No Circle scene is rendered into a host-visible GPU target.
- ⬜ Focus, text input, cursor, popups, effects, resize, DPR, and shutdown have
  not been exercised end to end in a foreign framework.
- ⬜ The experimental native API cannot be stabilized because Phase 7 does not
  exist.

The headless offscreen example proves raster rendering only; it is not an
external framework adapter.

**Exit status:** no complete interactive adapter exists.

### Cross-cutting gaps discovered during implementation

The original plan covered the major architectural phases, but the following
requirements were not explicit enough. They are now part of the plan rather
than optional follow-up work.

#### Embedded runtime and SDL ownership — Phase 6

- ⬜ Define an embedded-runtime construction mode that does not unconditionally
  call `SDL_Init(SDL_INIT_VIDEO)` and `SDL_Quit()`.
- ⬜ Replace or scope the global `circle::app` singleton so a host process,
  executable-with-plugins setup, or multiple independent runtimes has a defined
  lifetime model.
- ⬜ Make font lookup, shortcut registration, timers, and animation services
  explicit runtime/scene dependencies instead of incidental reasons to create
  an SDL application.
- ⬜ Specify who owns SDL initialization when both Circle and the host use SDL.

#### Public host-loop step and wake-up contract — Phase 6

- ⬜ Expose a supported single-step/tick API. `application::process_frame()` is
  private and `handle_event()` is protected, so a host cannot currently reuse
  Circle's timer/event dispatch without subclass workarounds.
- ⬜ Define how timer deadlines, animation demand, recursive live sources, and
  scene invalidation wake the host loop without polling SDL.
- ⬜ Decide whether a newly created pending scene must always be scheduled
  explicitly or whether the host contract provides an initial update request.

#### Existing host-window adoption — Phase 7 or explicit non-goal

The original GPU phase targets a borrowed context and FBO, but does not decide
whether Circle will ever adopt an existing `SDL_Window*` or another native
window handle.

- ⬜ Choose and document one of two contracts:
  - the host always presents a Circle raster/texture/FBO result; or
  - Circle can borrow an existing native window/drawable.
- ⬜ If window adoption is supported, define ownership, resize/DPR source,
  event filtering, context/drawable compatibility, presentation responsibility,
  thread affinity, and shutdown order.
- ⬜ If it remains unsupported, state that clearly in the stable public API,
  not only in the integration guide.

#### Public GPU result and synchronization — Phase 7

- ⬜ Decide whether zero-copy integration renders directly into a host FBO,
  exports a native texture handle, or supports both.
- ⬜ If native texture export is supported, specify API/backend type, layout or
  origin, synchronization/fences, lifetime token, and behavior after device
  loss. The current opaque `gfx::texture` is insufficient.
- ⬜ Add target/device compatibility validation before drawing effects or
  allocating layer intermediates.

#### Public dependency and packaging boundary — Phases 5-7

- ⬜ Ensure a foreign-host adapter can use the installed Circle package without
  reaching into `src/private` or Circle's private Skia/SDL build details.
- ⬜ Remove the need for host code to include SDL headers once normalized input
  exists.
- ⬜ Either replace the public custom-target dependency on raw `gfx::context` or
  explicitly stabilize and document the subset external targets may populate.

#### Thread affinity and destruction order — Cross-cutting

- ⬜ State and enforce which thread may mutate a scene, deliver input, render,
  activate a graphics device, and destroy GPU resources.
- ⬜ Define shutdown ordering for host services, scene, targets, exported
  textures, borrowed device/context, and the Circle runtime.
- ⬜ Add tests for destruction during callbacks, host resource invalidation,
  context loss, and every supported ownership order.

#### Real integration harness — Phase 8

- ⬜ Add at least one buildable adapter that uses only installed public headers
  and targets.
- ⬜ Run it in CI or an opt-in integration job with resize, DPR, input, text,
  focus, popups, effects, animations, device loss where possible, and clean
  shutdown.
- ⬜ Use that adapter to stabilize the generic host contracts before promising
  additional framework adapters.

## 9. Test matrix

Every major render feature should eventually run against the applicable cells:

| Feature | Native SDL raster | Native SDL GL | Browser raster | Browser WebGL | Owned raster | Owned texture | External native GL |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Rectangle/shape/text/image | required | required | required | required | required | required | required |
| Transform/clip/opacity | required | required | required | required | required | required | required |
| Layer/source capture | required | required | required | required | required | required | required |
| Glow/shadow/multi-effect | required | required | required | required | required | required | required |
| DPR and resize | required | required | required | required | required | required | required |
| Snapshot/readback | required | required | required | required | required | required | explicit only |
| Device replacement | n/a | required | n/a | required | n/a | required | required |
| External state preservation | n/a | n/a | n/a | n/a | n/a | n/a | required |
| Presentation | required | required | required | required | n/a | n/a | host-owned |

**Current matrix status: 🟡 partial.** Native raster/OpenGL and owned raster
have broad coverage; owned texture has focused GPU/effect/DPR coverage. Browser
smoke targets exist but require Chromium at runtime. The matrix has not been
systematically executed for every feature/target cell. Every External native GL
cell is ⬜ unavailable because Phase 7 has not started; “required” in that column
is a completion requirement, not a statement of current support.

The browser columns describe parity for the existing single presentation
window; they do not imply multi-window support. Browser smoke coverage must
also retain backend selection, RAF and quit behavior, second-window rejection,
and conservative software-renderer classification.

Scene and input tests should be target-independent wherever possible. GPU tests
remain opt-in when they require a display or hardware context. Raster tests must
stay headless under `CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy`.

## 10. Error handling and diagnostics

Use explicit results for expected target conditions and exceptions/errors for
contract violations.

Expected non-rendered outcomes include:

- zero-sized or minimized target;
- temporarily unavailable drawable;
- clean scene passed to `render_if_needed()`.

Contract/configuration failures include:

- incompatible target and graphics device;
- invalid DPR, dimensions, row-bytes, format, FBO, or sample metadata;
- recursive/concurrent rendering;
- external context not current when required;
- use after host resource invalidation;
- unsupported native format or API version.

Diagnostics should identify backend, device identity/generation, target kind,
logical/pixel size, DPR, format, and the failed lifecycle stage. Do not silently
render empty output for integration-contract errors.

## 11. Ownership, lifetime, and threading checklist

- `scene` owns its private root and top-level content/overlay items according to
  the existing `ptr` rules.
- Descendant and queue references remain `tracking_ptr` unless they are the
  established sole owner.
- `render_control` references but does not own its scene unless its public API
  explicitly chooses otherwise.
- An owned target owns its pixels/surface; a borrowed target never does.
- A borrowed graphics device never destroys the host's context/device.
- `gfx::texture` continues retaining Circle-side backend resources and device
  identity.
- Host handles need a documented invalidation point before native destruction.
- The initial implementation is single-threaded: scene mutation, input routing,
  and rendering happen on the declared scene/render thread.
- Moving rendering to another thread is a separate design requiring sync and
  immutable render state; do not imply it accidentally.
- Destruction order must be tested with scene-first, target-first, and
  device/host-first shutdown wherever the contract permits it.

## 12. Main risks and mitigations

### Lost updates during render

Mitigation: revision-based dirty tracking; consume only a successfully rendered
revision.

### Cross-scene deferred work

Mitigation: scene-owned polish queues and tracking references.

### GPU cache reuse on the wrong device

Mitigation: preserve device identity in every texture/effect cache key and
invalidate on generation replacement.

### Foreign GL state corruption

Mitigation: a strict begin/end contract, Ganesh state reset, explicit state
restoration policy, and integration tests around bindings, viewport, scissor,
blend, stencil, and framebuffer state.

### Lifetime bugs with borrowed resources

Mitigation: non-owning descriptors, invalidation tokens/callbacks, no implicit
destruction, and explicit shutdown ordering.

### Public API becoming backend-shaped

Mitigation: backend-neutral scene/control/target concepts with native handles in
separate experimental headers.

### Input rewrite changing control behavior

Mitigation: characterize existing behavior first and run the same routing tests
through direct Circle events and the SDL adapter.

### Scope expanding into a complete application-framework rewrite

Mitigation: ship raster rendering, scene extraction, input normalization, and
external GPU adoption as separate milestones with independent value.

## 13. Documentation deliverables and status

- ✅ `architecture.md` contains the scene/target/window ownership graph.
- 🟡 `rendering-architecture.md` documents native and browser schedulers, but
  its window-rendering section still describes the pre-`scene` dirty/render
  flow and it has no supported host-driven frame flow.
- 🟡 `gpu-rendering.md` documents Circle-owned device lifetime, recovery, DPR,
  and tests. Borrowed device lifetime, external targets, synchronization, and
  state boundaries cannot be documented as supported because Phase 7 is absent.
- ✅ Raster framebuffer layout, premultiplied RGBA8888 format, row-bytes, DPR,
  and borrowed-memory lifetime are documented in the API and
  [external framework guide](external-framework-integration.md).
- ✅ Logical input coordinates, pointer state, wheel units, key/modifier data,
  committed text, composition, and the optional SDL adapter are documented in
  the external framework guide.
- ✅ A headless offscreen example exists.
- ⬜ No external OpenGL example exists.
- ⬜ No chosen Qt/Godot/custom-engine adapter guide exists. The generic
  external framework document is a current-capability guide, not proof of an
  end-to-end adapter.

## 14. Overall completion criteria and status

The full plan is complete only when every required item below is done:

- ✅ An ordinary Circle application behaves as before through `window`.
- ✅ A scene renders to owned or borrowed CPU memory without a presentation
  window.
- ✅ A host can observe coalesced update requests and render a static/reactive
  raster scene on demand.
- 🟡 Items, layers, effects, and DPR share one recursive drawing path across
  current targets, but `window::snapshot()` is still a separate top-level
  capture path and the full target matrix is incomplete.
- ✅ Core input and controls no longer depend on SDL event structures.
- 🟡 A foreign loop can drive platform-neutral input and schedule raster frames,
  but cannot fully drive animations, timers, or recursive live sources through
  a supported API.
- ⬜ An adopted OpenGL/OpenGL ES device renders to a non-SDL, nonzero
  framebuffer or texture.
- ⬜ Circle never owns or presents borrowed host resources under a tested
  external-device contract.
- ⬜ External target/device loss, invalidation, synchronization, and shutdown
  are deterministic and tested.
- 🟡 Architecture and current integration limitations are documented, but the
  final native-device and adapter lifetime rules do not exist yet.
- ⬜ Embedded runtime construction has an explicit SDL initialization/shutdown
  ownership policy and does not require a process-global `circle::app`.
- ⬜ A host-facing clock/timer/wake-up contract can drive all continuous work
  without Circle owning the event loop.
- ⬜ Scene, render, device activation, callbacks, and destruction have a
  documented and enforced thread-affinity contract.
- ⬜ At least one real framework adapter builds against installed public Circle
  APIs and exercises rendering, input, animations, services, resize/DPR, and
  shutdown end to end.

**Current conclusion:** the offscreen rendering milestone is implemented; the
full external-framework integration plan is not.
