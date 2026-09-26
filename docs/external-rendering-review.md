# Review of the external rendering plan

Companion notes to [external-rendering-implementation-plan.md](external-rendering-implementation-plan.md).
They record where the implementation deliberately deviates from the plan and
why, and which parts of the plan are worth doing now versus later.

## Verdict

The direction is right. Circle's item drawing is already target-agnostic
(tests render into raw Skia surfaces, effects allocate through
`gfx::make_surface()`), and the real coupling is exactly where the plan says it
is: invalidation ends in `window::request_update()`, controls reach theme,
focus and overlay through `item::window()`, and `window` mixes scene state,
input routing and SDL presentation. Splitting those apart is a prerequisite
for any offscreen or embedded use and mirrors the proven Qt Quick split.

The plan is, however, heavier than the library it describes. It specifies
five roles, eight phases and a seven-column test matrix for a codebase whose
entire window/render loop is ~800 lines. Several of its abstractions have no
second implementation in sight. The notes below trim it to what earns its
keep now, and keep the rest as a roadmap.

## Deviations adopted in the implementation

### 1. `window` derives from `scene` instead of composing it

The plan (§3.2, §7.1) asks `window` to *contain* a `scene` and to keep
`window::width`, `theme`, `content_item` and `overlay` alive through
"reference data members or proxy properties", while itself warning that this
may be fragile. It is: `property<T>` is not copyable, bindings attach to a
specific instance, and two bound copies of `width`/`theme` would duplicate
state the plan explicitly wants to avoid.

Inheritance removes the problem entirely. Every existing member keeps its
exact name, type and identity, and `window` only adds what is SDL-specific
(native surface, `screen`, cursor/text-input services, snapshot, vsync). This
is also Qt's actual model: `QQuickWindow` *is* the scene host, and a
render-controlled offscreen scene is still a `QQuickWindow`.

The plan's real concern — that a CPU buffer or texture must not pretend to have
focus, theme or popups — is still honored: targets are not scenes, and
`raster_target`/`texture_target` derive from `render_target` only.

### 2. No separate `render_control` class (for now)

`render_control` as sketched owns no state besides a reentrancy flag and a
`frame_rendered` signal, and it is always 1:1 with a scene. Qt needs a separate
class because `QQuickWindow` is also a native window; Circle's `scene` is not.
The frame algorithm therefore lives in `scene::render(render_target&)` and
`scene::render_if_needed(render_target&)`. If a second controller strategy
(threaded rendering, render-thread handoff) ever appears, extracting the class
is mechanical.

### 3. A boolean pending flag instead of update revisions

The revision counter solves a real problem — a mutation during a frame must not
be lost — but the problem is fully solved by ordering:

1. polish the scene (changes made here are part of this frame);
2. clear the pending flag;
3. begin the target frame — on failure restore the flag;
4. render and end the frame; any `request_update()` from here on re-arms the
   flag and emits `update_requested` again.

The existing `window::redraw()` already cleared its flag first, so the only
actual bug was that a failed `begin_frame()` consumed the update. That is now
fixed. A revision number would add public surface without an observable
difference.

### 4. Platform services are virtual hooks on `scene`

Instead of a separate `platform_input_services` interface, `scene` exposes
`set_cursor()`, `start_text_input()` and `stop_text_input()` as virtual no-ops
that `window` overrides. This keeps the existing `window` API verbatim and gives
an embedding host exactly one class to subclass. A pluggable services object
can still be added later without breaking anything.

### 5. Scene-local polish queue is deferred

The global polish queue is shared by all windows today and is drained by every
`polish_tree()`. Draining another scene's pending polish is harmless — polish
is idempotent and would be required before that scene's next frame anyway — and
cross-scene isolation only becomes a correctness issue with multithreaded
rendering, which the plan itself rules out. Moving the queue is cheap once it
matters; it is not worth the extra lifetime bookkeeping now.

### 6. Input routing and the event data model are platform-neutral

Phase 5 followed after the initial scene extraction. `circle::event` now owns
focused pointer, wheel, key, committed-text, and composition payloads with no
SDL types. Controls and pointer handlers consume those values, including the
event's modifier and pressure state, instead of reading raw `SDL_Event` fields
or SDL global state.

Hosts use the focused `scene::send_*_event()` entry points. Native Circle
windows translate through the separate public `sdl_input_adapter`; SDL remains
in window lifecycle, timers, clipboard, and platform services, but is no longer
part of the core input-routing contract. Existing native integration tests still
exercise raw SDL at that boundary, while scene/control tests use Circle events.

IME composition is represented and routed, but the built-in text editor does
not yet render preedit text or communicate a candidate rectangle to the host.

### 7. `render_target` is a small public virtual interface

The plan wants `render_target` internal with public factories. Since `scene`
must accept targets from user code (offscreen rendering is the headline
feature), the base class is public, but its frame hooks take only the existing
`gfx::context` and stay free of SDL/Skia includes. `begin_frame()`/`end_frame()`
are protected and called only by `scene`, so users cannot unbalance them.

## Parts of the plan to keep as roadmap

- **IME follow-up:** render preedit/composition in `text_edit` and expose the
  caret/candidate rectangle through host text-input services.
- **Phase 6 (host-driven loop):** `animation_driver` is already subclassable
  (`advance()` is protected), so a host clock is mostly documentation. The
  remaining gap is that fonts and timers still assume a Circle `application`,
  and the default timer driver only advances inside `application::exec()`.
  In practice an offscreen scene with animated controls (e.g. a `check_box`
  indicator) renders its initial animation state until something advances the
  driver; `examples/offscreen` disables theme animations for that reason.
- **Phase 7 (borrowed GL device / external FBO):** worth doing only against a
  concrete host. The `render_device` split into owned/borrowed modes and an
  FBO-metadata target are well specified in the plan and can follow it
  directly.
- **§9 test matrix:** keep as an aspiration; the browser and GPU columns will
  remain opt-in and cannot run in the default headless CI.

## Smaller remarks on the plan itself

- §4 item 8 and §6.3 treat the global polish queue as a correctness problem; it
  is not one in a single-threaded design (see §5 above).
- §6.1 lists `update_revision()` as observable state; nothing in the plan
  consumes it besides the controller, which is internal.
- §6.4 asks for "graphics-device identity" in `frame_info`; `gfx::context`
  already carries the device, and cache keys already use it.
- §6.6 says `render_control` "must not silently rewrite arbitrary scene
  properties" and then relies on `window` binding scene size to the target.
  With `window` being the scene this is naturally true: `window::width` *is*
  the scene width and drives the SDL window size, as before.
- The plan does not mention `shortcut`, which is bound to a concrete `window`
  and dispatched from `window`'s key handler. Shortcuts now bind to a `scene`
  (a `window` still converts implicitly).
- `object::window_`/`set_window()` are dead code, as the plan notes; they are
  left untouched here.

## What was implemented

- `circle::scene` (`include/circle/scene.hpp`): logical size, theme,
  content/overlay roots, focus, hover and grab state, input routing,
  `update_requested`, `update_pending()`, `render()`, `render_if_needed()`,
  `frame_rendered`, and virtual platform hooks.
- `scene_content_item` (the old `window_content_item` remains as an alias),
  `item::scene()`, `item::map_to_scene()`; `item::window()` and
  `map_to_window()` forward for compatibility.
- Controls (theme, popups, focus, text input, animations) depend on `scene`,
  not `window`.
- `pointer_event`, `wheel_event`, `key_event`, `text_input_event`, and
  `input_method_event` form the native-free input contract; `scene` exposes a
  focused sender for each one.
- `sdl_input_adapter` translates native SDL input only at the platform boundary;
  controls and handlers use normalized positions, pointer IDs, buttons,
  modifiers, pressure, timestamps, and owned text.
- `render_target` plus two public targets (`include/circle/render_target.hpp`):
  - `raster_target`: owned pixels or caller-provided memory with explicit
    row-bytes; exposes `pixels()` and `texture()`;
  - `texture_target`: GPU-backed offscreen surface producing `gfx::texture`,
    failing loudly when no GPU device is available.
- `window` derives from `scene` and renders through an internal SDL window
  target; application scheduling, snapshots, Emscripten RAF behavior and
  renderer diagnostics are unchanged.
- `examples/offscreen`: a headless controls scene written to a PPM file.
- A GPU case in `test/gpu_test.cpp` (opt-in) renders a scene with an effect
  into a `texture_target` at DPR 2 and resizes it.
- Tests in `test/scene_test.cpp` cover headless rendering with no SDL window,
  DPR 2, borrowed memory with row padding, invalid descriptors, update
  coalescing, failed targets, reentrancy, independent themes, popups and focus
  in an offscreen scene, and injected input.
