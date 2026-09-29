# External rendering and scene-host separation plan

**Overall status: ✅ implemented.**

All eight phases are complete, with the deliberate structural deviations
recorded in [external-rendering-review.md](external-rendering-review.md).
Circle now supports windowless scenes, host-driven timers and animations,
platform-neutral input with IME preedit, owned/borrowed CPU targets, and direct
rendering into a host-owned native OpenGL/OpenGL ES framebuffer. The buildable
end-to-end adapter is
[`examples/external-sdl-host`](../examples/external-sdl-host/README.md).

| Phase | Status | Implemented result |
| --- | --- | --- |
| 0. Characterization | ✅ Done | Baseline behavior and ownership boundaries are covered and documented |
| 1. Render-target boundary | ✅ Done ↪️ | Public targets share one frame lifecycle; raw `gfx::context` remains protected internal SPI |
| 2. Scene extraction | ✅ Done ↪️ | Windowless `scene`, scene-local polish, focus/overlay/input; `window : scene` |
| 3. Frame control | ✅ Done ↪️ | Reentrant-safe frame algorithm lives directly in `scene` |
| 4. Raster/texture targets | ✅ Done | Owned/borrowed CPU memory and Circle-owned GPU textures |
| 5. Platform-neutral input | ✅ Done | Pointer/key/wheel/text/composition, SDL adapter, preedit and IME area |
| 6. Host-driven loop | ✅ Done | SDL-free `runtime`, manual clock, deadlines, wake and balanced continuous demand |
| 7. Borrowed OpenGL/FBO | ✅ Done | Borrowed desktop GL/GLES device, FBO metadata, state callbacks, invalidation/readback |
| 8. Real host adapter | ✅ Done | External SDL/OpenGL host owns window, context, loop, events and presentation |

The item-by-item implementation record starts in Section 8. The supported
embedding recipes, class diagram, lifetime and limitations are documented in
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

## 4. Baseline at plan start and extraction boundaries

The implementation at the start of this plan already proved item drawing was not inherently
window-bound:

- unit tests construct a raster `SkSurface`, populate `gfx::context`, and call
  `item::render()` directly;
- effects allocate compatible intermediates through `gfx::make_surface()`;
- `gfx::texture` already hides the underlying `SkImage` and retains device
  identity;
- `window::snapshot()` already captures a scene through an offscreen surface.

The coupling that had to be removed was elsewhere:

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
- A general windowless scene snapshot renders into a CPU-backed target because
  a bare `scene` has no selected GPU device. `window::snapshot()` uses its
  active backend; an external GPU host renders directly to its supplied target.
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

### 7.3 Native API stabilization

Keep the first foreign OpenGL factory narrow while prototyping because native
integration contracts are difficult to change once exposed. Stabilize it only
after a real adapter and failure/lifetime tests exist. Keep backend-neutral
headers free of GL and SDL includes, and place native descriptors behind an
explicit header. The delivered `circle/opengl.hpp` boundary now meets those
conditions.

Document:

- ownership of every pointer/handle;
- required calling thread;
- current-context requirements;
- permitted target changes between frames;
- state reset/restoration;
- device-loss notification;
- shutdown order.

## 8. Implementation phases and final status

Status markers used below:

- ✅ **Done** — implemented and covered sufficiently to use.
- ↪️ **Deliberate deviation** — the delivered structure differs from the
  illustrative design without dropping the required behavior.
- 🚫 **Explicit non-goal** — intentionally outside the completed contract.

### Phase 0 — Characterization and terminology — ✅ Done

- Existing native raster/OpenGL, browser, item/effect, input, focus, popup,
  resize, DPR and snapshot behavior has regression coverage.
- Ownership and scheduling boundaries are documented in the architecture,
  rendering, GPU and external-framework guides.
- The practical matrix is split between headless default tests, an opt-in GPU
  target and the WASM smoke build. Physical driver/browser combinations remain
  environment validation, not missing architecture.

### Phase 1 — Render-target boundary — ✅ Done ↪️

- `render_target` provides protected balanced begin/end/abort hooks.
- SDL windows, owned/borrowed raster memory, Circle-owned GPU textures and
  external OpenGL FBOs all enter the same `scene::render()` path.
- Failed acquisition retains the scene update; recursive rendering returns
  `busy`; exceptions abort the active target frame.
- ↪️ A separate move-only `render_frame` object was unnecessary for the
  synchronous single-threaded contract. The frame context stays protected.
- ↪️ `gfx::context` remains visible to custom target subclasses as internal
  SPI. External adapters are documented to use the supplied concrete targets,
  not populate it themselves.

### Phase 2 — Extract `scene` — ✅ Done ↪️

- `scene` owns logical size, theme, root/content/overlay, focus, hover, grabs,
  input routing, invalidation and platform-service hooks.
- Items resolve `scene()`; window-only assumptions were removed from controls.
- Polish queues are scene-local and use tracking references. Unattached trees
  still polish synchronously and sibling-scheduled work drains before paint.
- Moving/destroying subtrees releases stale scene interaction state.
- ↪️ `window` derives from `scene` instead of proxying duplicated reactive
  properties. Targets remain independent and do not acquire scene semantics.

### Phase 3 — Frame control — ✅ Done ↪️

- `render()` and `render_if_needed()` implement polish, target acquisition,
  clear policy, shared tree rendering, submission, dirty bookkeeping and
  `frame_rendered`.
- Updates raised during painting survive for the next frame.
- ↪️ The controller is not a separate class because it has no independent
  strategy or state in the current single-threaded renderer.
- ↪️ Ordered pending-flag handling provides the required observable semantics
  without exposing an unused revision counter.

### Phase 4 — Raster and texture targets — ✅ Done

- `raster_target` owns pixels or wraps caller memory with explicit row bytes,
  DPR and premultiplied RGBA8888 lifetime rules.
- `texture_target` creates compatible GPU intermediates without CPU fallback.
- `scene::snapshot()` and `window::snapshot()` use the same top-level target
  frame path without consuming a pending presentation or publishing a false
  `frame_rendered`; readback remains explicit.
- ↪️ A bare `scene::snapshot()` is CPU-backed rather than selecting an implicit
  GPU device. External hosts already have an explicit render target/device.
- Headless offscreen rendering uses `runtime` and no native window.

### Phase 5 — Platform-neutral input and scene routing — ✅ Done

- Public core events contain no SDL types and own their UTF-8 payloads.
- Scene routing handles mouse/touch/pen, wheel, focus, keys, shortcuts,
  committed text, grabs and cancellation in logical coordinates.
- Consumption is returned through `accepted`; wheel bubbling stops when
  accepted. The current single-active-pointer limitation is enforced and
  documented instead of allowing one pointer to overwrite another's grab.
- The optional public SDL adapter is isolated at the host boundary.
- Synthetic SDL mouse events generated from touch/pen are filtered.
- Built-in `text_edit` displays IME preedit, selection and composing caret,
  and publishes the logical candidate rectangle through
  `scene::set_text_input_area()` outside drawing. Clipboard access is a scene
  platform service.

### Phase 6 — Host-driven frame and animation integration — ✅ Done

- `runtime` owns fonts, shortcuts, deterministic timers and the manual
  animation driver without initializing SDL.
- `advance(delta)`, `state().next_timer`, `wake_requested` and
  `continuous_render_changed` provide the host-loop contract.
- `continuous_render_token` balances explicit frame demand with RAII.
- `application` builds on `runtime`; its SDL ownership may be internal or
  externally managed.
- Runtime, timer, animation, destruction-during-callback and thread-affinity
  behavior has focused tests.

### Phase 7 — External native OpenGL/OpenGL ES — ✅ Done

- `external_opengl_device` adopts a borrowed context through activation,
  procedure lookup, validity, submit, state-save/restore and current-context
  callbacks. It never destroys the host context.
- `external_opengl_target` wraps FBO 0 or a nonzero FBO with explicit pixel
  size, DPR, sample/stencil metadata, RGBA8 format and origin.
- Layers and effects allocate on the same borrowed Ganesh device.
- Resize replaces framebuffer metadata without replacing scene identity.
- Explicit invalidation handles loss and host-first teardown; unavailable
  targets retain pending updates.
- The GPU integration test covers a nonzero FBO, DPR, a layer/intermediate,
  readback, resize, invalidation and restoration of framebuffer, viewport,
  scissor, blend and stencil-related host state.
- 🚫 The chosen zero-copy contract is direct render into the host FBO. Exporting
  a native Circle texture handle and adopting borrowed WebGL are not part of
  this phase.

### Phase 8 — External adapter and stabilization — ✅ Done

- `examples/external-sdl-host` is a real custom-host adapter: it uses
  `runtime`, subclasses `scene` for platform services, owns SDL/window/GL
  lifecycle, forwards events, advances deadlines and animations, updates
  resize/DPR metadata, renders to the host framebuffer and performs swap.
- It exercises focus/text/IME, cursor, popups/overlay, layer/effect rendering,
  timers, animation and clean shutdown.
- Its source includes only public Circle headers and can be configured as a
  standalone consumer of installed `circle::core` and SDL3 packages.
- The generic integration guide is derived from this executable contract.
- `--smoke-test` renders and presents one frame, then performs a controlled
  shutdown for automated integration checks.
- A fresh-prefix install and standalone consumer build verify that the adapter
  depends only on installed public headers and the exported CMake target.
- The offscreen executable is a default CTest smoke test; the external host is
  registered together with the opt-in GPU suite.

### Post-review hardening — ✅ Done

The findings in `external-rendering-code-review.md` were addressed after the
initial eight phases:

- snapshots preserve presentation state, report busy/unavailable failures and
  retain both `window::snapshot()` overload families;
- native and example host clocks preserve truncated sub-millisecond remainder;
- external GL wrapper destruction invalidates shared cached device state, and
  borrowed renderer detection queries `GL_RENDERER` when needed;
- neutral input has working acceptance, deterministic single-pointer behavior,
  SDL synthetic-event filtering, named Tab/F1–F12/digit/A–Z keys and documented
  wheel/timestamp units;
- text editing uses host clipboard hooks and publishes IME geometry outside
  draw/snapshot paths;
- `texture_target` diagnoses missing SDL video initialization;
- shortcut ambiguity dispatch uses tracking references, and dead per-object
  window storage was removed;
- snapshot, input, IME, clipboard, shortcut and external-device lifetime
  regressions have focused tests.

### Cross-cutting decisions closed during implementation

- **Runtime and SDL ownership:** `runtime` is SDL-free; `application_options`
  explicitly selects SDL initialization ownership.
- **Wake-up:** scene invalidation, runtime deadlines and continuous demand are
  independent observable signals/state.
- **Existing host window adoption:** 🚫 unsupported. The host keeps its window
  and presents Circle's raster buffer or FBO output.
- **GPU result:** direct host-FBO rendering is supported; native texture export
  is an explicit non-goal for this version.
- **Packaging:** the adapter needs no private Skia or Circle source headers.
- **Threading:** mutation, input, render and GPU destruction stay on the
  construction thread; this is enforced for runtime/scene/device operations.
- **Shutdown:** the integration guide defines the supported invalidation and
  destruction sequence.

## 9. Verification matrix

| Area | Headless default suite | Native GPU suite | WASM |
| --- | --- | --- | --- |
| Window/scene behavior | required | focused | smoke |
| Raster/offscreen/snapshot | required | readback | build/smoke |
| Input/focus/popup/IME | required | adapter example | build/smoke |
| Layers/effects/DPR | raster coverage | broad + external FBO | smoke |
| Host runtime/timers/animation | required | adapter example | build |
| External GL state/loss/resize | n/a | opt-in integration | n/a |

The external test is part of `circle-gpu-test`; CTest registration remains
opt-in with `-DCIRCLE_GPU_TEST=ON` because it requires a real OpenGL display.
The default suite remains display-independent with
`CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy`. Browser runtime smoke still
depends on Chromium being present in the environment.

The post-review local verification on 2026-09-28, followed by the final plan
audit on 2026-09-29, produced:

- native debug build: complete;
- headless raster/default CTest suite, excluding the GPU label and including
  the offscreen smoke test: **257/257 passed**;
- native GPU binary on an NVIDIA RTX 3060: **152 assertions in 4 test cases**;
- GPU-labeled CTest under the documented headless prefix, including external
  SDL host smoke: **2/2 passed**;
- full WASM debug build: complete, including the WASM smoke executable and all
  examples. The final audit also removed a Clang/Emscripten overload ambiguity
  between `window::snapshot()` and `scene::snapshot()`;
- browser smoke tests in headless Chromium: **2/2 passed** (`opengl` and
  `raster`) after reconfiguring a build cache that predated the Chromium
  install. The first run exposed a raster-mode regression: a runtime timer could
  fire in the first frame while SDL had switched the main loop to `setTimeout`;
  `process_frame()` now restores RAF timing before runtime callbacks.

## 10. Error handling and diagnostics

Expected non-rendered outcomes use `render_result`: a clean scene, temporarily
unavailable target or context invalidation. Contract violations throw with the
target/device stage identified: invalid dimensions/DPR/format/metadata,
unpaired state callbacks, missing context callbacks, recursive frame misuse or
wrong-thread access. External GPU requests never silently fall back to CPU.

## 11. Ownership, lifetime and threading

- Scene roots own the visual tree; deferred references use `tracking_ptr`.
- Owned targets own their storage; borrowed raster targets and external GL
  targets never own host memory, FBOs, contexts, windows or presentation.
- The host keeps borrowed resources alive through the target/device wrapper.
- Scene mutation, event delivery, runtime advancement, rendering and external
  GPU destruction occur on the construction thread.
- The host invalidates the device before destroying a lost/live context.
- Full shutdown order is specified and demonstrated in the external guide.

## 12. Risks and delivered mitigations

- Lost updates: the pending flag is cleared before acquire/draw and re-armed by
  mutations or failures.
- Cross-scene work: polish queues are scene-owned.
- Wrong-device caches: textures and effect/layer caches retain device identity.
- GL corruption: Ganesh reset plus paired host save/restore callbacks and tests.
- Borrowed lifetime: explicit invalidation and no foreign-resource destruction.
- Backend leakage: native descriptors live in `circle/opengl.hpp`; normal
  scene/input/target headers remain platform-neutral.

## 13. Documentation deliverables — ✅ Done

- [Architecture](architecture.md) describes runtime/scene/target/window
  ownership and includes the inheritance diagram.
- [Rendering architecture](rendering-architecture.md) describes native,
  browser and external host schedulers.
- [GPU rendering](gpu-rendering.md) covers owned and borrowed devices, state,
  DPR, loss and integration tests.
- [External framework integration](external-framework-integration.md) is the
  end-user recipe and lifetime contract.
- [External SDL/OpenGL host](../examples/external-sdl-host/README.md) is the
  public-API proof adapter.
- The offscreen example covers the SDL-free raster path.

## 14. Overall completion criteria — ✅ Complete

- Ordinary `application` + `window` behavior remains available.
- Scenes render without a window to owned/borrowed CPU storage.
- Hosts receive coalesced updates and drive reactive or continuous frames.
- Items, layers, effects and snapshots use the shared scene frame path.
- Input, committed text and IME composition are framework-neutral.
- Cursor, IME and clipboard behavior are supplied through scene host services.
- Foreign loops drive Circle fonts, shortcuts, timers and animations without
  calling `application::exec()`.
- Borrowed desktop GL/GLES renders to host-owned FBOs with explicit state,
  metadata, invalidation and presentation ownership.
- A buildable external host proves resize, DPR, input, popup, effect, animation
  and shutdown behavior using installed public interfaces.

Future backends or texture-export APIs can extend these contracts; they are not
unfinished work in this plan.
