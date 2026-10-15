# Embedded rendering redesign plan

> Historical implementation record, not the current API or build instructions.
> See the [user guide](../user-guide.md), [architecture](../architecture.md),
> [QML guide](../qml-guide.md) and [roadmap](../roadmap.md) for current contracts.

**Status: implemented.**

This plan extends the existing external-rendering implementation with a
single-object facade. It does not introduce a second renderer and does not
replace the existing low-level API. The current implementation has already
proved that Circle can render without owning an SDL window; its explicit
`runtime`, `scene`, `render_target`, `external_opengl_device`, scheduling
signals and context callbacks remain useful for advanced integrations. The
missing piece is a simpler API for a frame-driven plugin that only needs to
implement a host's view interface.

The redesigned integration starts from this host contract:

```cpp
class custom_view
{
public:
    virtual ~custom_view() = default;
    virtual void init(void* opengl_context) = 0;
    virtual void set_size(int width, int height) = 0;
    virtual void on_update(float dt) = 0;
    virtual void on_render() = 0;
    virtual void on_event(event_t event) = 0;
};
```

The host knows nothing about Circle. A plugin implements `custom_view`, owns a
single `circle::embedded_view`, translates its native events to Circle events,
and forwards the five lifecycle calls. No Circle-specific host extension,
shared runtime, event-loop adapter, scheduler injection or render-target object
is required.

## 1. Goals

1. Make the normal integration consist of one public Circle object owned by
   the plugin.
2. Allow several independently developed SO/DLL plugins to create Circle views
   on the same host thread without coordinating with one another.
3. Let every view own its clock, timers, animations, scene state and event
   queue so one plugin cannot advance or block another plugin's runtime.
4. Render into the OpenGL/OpenGL ES context and framebuffer that are current
   when the host calls `on_render()`.
5. Drive timers and animations directly from `on_update(dt)`; the host does
   not provide a Circle scheduler or event loop.
6. Accept complete, platform-neutral Circle events synchronously, with an
   optional thread-safe posted-event path for producers on other threads.
7. Preserve Circle's existing item rendering, controls, layers, effects,
   focus, overlay, text input and reactive behavior.
8. Keep the existing Circle-owned `application` and `window` mode working.
9. Make plugin unload and context replacement safe and deterministic.

## 2. Non-goals

- Do not make the host include Circle headers or link against Circle.
- Do not require the host to create or share a Circle runtime.
- Do not require `SDL_PollEvent()`, an SDL window or SDL video initialization.
- Do not require the host to forward dirty notifications, timer deadlines or
  continuous-frame state. A host that already calls `on_update()` and
  `on_render()` every frame provides all required scheduling.
- Do not expose `scene`, `render_target` or the borrowed GL device as required
  parts of the common embedding API.
- Do not introduce a process-wide or thread-local runtime singleton shared by
  unrelated plugins.
- Do not support Vulkan, Metal, Direct3D or a host-owned WebGL context in the
  first implementation.
- Do not infer arbitrary engine event layouts. Event translation remains the
  plugin adapter's responsibility.
- Do not promise native cursor, clipboard or IME integration when the host
  exposes no corresponding API. These services are optional extensions.

The current low-level external-hosting API remains a supported advanced API.
The facade must compose it instead of duplicating its rendering, input or
lifetime machinery. A future breaking change to that API requires a separate
proposal and is not authorized by this plan.

## 3. Relationship to the existing implementation

The existing implementation is the foundation of the facade:

| Existing public concept | Role behind `embedded_view` | Advanced use that remains public |
| --- | --- | --- |
| `runtime` | one private instance per view | explicit clocks, scheduling and service ownership |
| `scene` | private item tree, input routing and frame preparation | reactive/event-driven hosts and custom scene control |
| `external_opengl_device` | acquired by the current-context adapter | explicit context callbacks and unusual GL loaders |
| `external_opengl_target` | refreshed from the current framebuffer | explicit target metadata and target lifetime control |
| `raster_target` | test and optional CPU implementation of the facade | CPU framebuffers, offscreen rendering and snapshots |

There must be one rendering implementation below both APIs. In particular,
`embedded_view::render()` creates or refreshes the existing external OpenGL
device/target objects internally and delegates scene preparation and drawing
to the existing scene path. It must not copy scene traversal, input routing,
effect handling or Ganesh lifetime logic into a facade-specific path.

The two supported integration levels are therefore:

1. **Default, frame-driven facade:** `embedded_view` for a host that already
   calls update and render every frame and has a current GL context.
2. **Advanced, explicit integration:** the existing runtime/scene/target API
   for reactive hosts, CPU targets, offscreen work, snapshots, explicit
   scheduling and hosts that must supply custom context callbacks.

The default documentation starts with the facade. The advanced documentation
continues to describe the lower-level API and its additional capabilities.

## 4. Minimal host contract

No injected service object is required, but rendering cannot be correct
without a few lifecycle invariants. They belong to the generic `custom_view`
contract rather than to a Circle-specific integration layer:

1. `init()`, `set_size()`, `on_update()`, `on_render()` and synchronous input
   delivery for a view run serially on one owner thread.
2. The supplied OpenGL/OpenGL ES context is current during `init()` and
   `on_render()`.
3. Before `on_render()`, the host binds the framebuffer and viewport intended
   for the view. The host presents or composites it after `on_render()`.
4. The context remains alive until the plugin view is destroyed or reinitialized.
5. `set_size()` defines the logical coordinate space. Its basic overload uses
   DPR 1; an optional Circle-only overload accepts an explicit DPR for hosts
   that expose logical and physical sizes separately.
6. `on_update(dt)` receives elapsed host time in seconds. Paused or time-scaled
   hosts pass their already adjusted delta.

The initial implementation targets a complete framebuffer whose dimensions
match the current viewport. Rendering into an offset sub-rectangle of a larger
framebuffer must be validated separately in Phase 0; it must not be claimed
until the backend can determine the attachment size and transform safely.

## 5. Public API

The exact names may change during header review, but the public shape should be
equivalent to the following:

```cpp
namespace circle {

enum class embedded_gl_state_policy
{
    preserve,
    host_resets
};

struct embedded_view_options
{
    embedded_gl_state_policy gl_state{embedded_gl_state_policy::preserve};
};

class embedded_view
{
public:
    explicit embedded_view(embedded_view_options options = {});
    ~embedded_view();

    embedded_view(const embedded_view&) = delete;
    embedded_view& operator=(const embedded_view&) = delete;

    // Called while the supplied context is current. The pointer is an opaque,
    // stable identity; Circle does not own it.
    void initialize_opengl(void* context_identity);
    void set_size(int logical_width, int logical_height,
                  float device_pixel_ratio = 1.0f);

    // Advances only this view's timers and animations and drains its posted
    // event queue.
    void update(std::chrono::nanoseconds elapsed);

    // Renders into the framebuffer currently bound in the initialized context.
    // It submits Circle work but never swaps or presents.
    render_result render(render_options options = {});

    bool handle_event(pointer_event&);
    bool handle_event(wheel_event&);
    bool handle_event(key_event&);
    bool handle_event(text_input_event&);
    bool handle_event(input_method_event&);
    bool handle_event(event&);

    // Optional asynchronous delivery. The value is owned by the queue and is
    // dispatched on the next update(); acceptance cannot be returned.
    bool post_event(event value);

    void cancel_pointer_sequence();
    bool update_pending() const;

    // Constructs and attaches content to this view. Runtime selection after
    // attachment follows object ownership, not ambient activation.
    template<class Item, class... Args>
    ptr<Item> make_content(Args&&... args);

    // Construction convenience for currently unattached objects. Correctness
    // of already attached objects must not depend on this scope.
    template<class Function>
    decltype(auto) invoke(Function&& function);

    item& content_item();
    item& overlay();
    property<circle::theme>& theme();

    // Safe after context loss and idempotent. GPU resources are abandoned if
    // the old context cannot be made current.
    void abandon_context() noexcept;

private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace circle
```

The common adapter is intentionally small:

```cpp
class plugin_view final : public custom_view
{
public:
    void init(void* context) override
    {
        view_.initialize_opengl(context);
        root_ = view_.make_content<plugin_ui>();
    }

    void set_size(int width, int height) override
    {
        view_.set_size(width, height);
    }

    void on_update(float dt) override
    {
        view_.update(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::duration<float>{dt}));
    }

    void on_render() override
    {
        view_.render();
    }

    void on_event(event_t source) override
    {
        auto event = translate_to_circle(source);
        view_.handle_event(event);
    }

private:
    circle::embedded_view view_;
    circle::ptr<plugin_ui> root_;
};
```

This example is the acceptance-level API. If the final implementation requires
the plugin to create a separate runtime, scene, target, device, scheduler or
event-loop object, the facade has failed its primary goal.

`embedded_gl_state_policy::preserve` is the safe default: the call behaves as
a transparent plugin boundary and restores the documented host GL state.
`host_resets` is an opt-in performance mode for engines whose plugin contract
already says that graphics state is undefined after a render callback. It does
not add a mandatory host service or callback. Making `host_resets` the default
would be faster, but would contradict the stated requirement that an otherwise
generic `custom_view` host needs no Circle-specific behavior.

## 6. Ownership and internal architecture

The public facade owns all Circle-specific state:

```text
host application
  |
  +-- plugin-a.so/dll
  |     `-- embedded_view A
  |           +-- runtime A
  |           +-- scene state A
  |           +-- posted events A
  |           `-- framebuffer binding A
  |
  +-- plugin-b.so/dll
  |     `-- embedded_view B
  |           +-- runtime B
  |           +-- scene state B
  |           +-- posted events B
  |           `-- framebuffer binding B
  |
  `-- host-owned GL context and presentation
              `-- internal Circle GPU device cache
                  keyed by owner thread + context identity
```

`scene`, `render_target` and external device types remain implementation
boundaries behind `embedded_view` and public building blocks of the advanced
API. They are hidden only from the normal integration recipe. Public facade
complexity and internal separation are independent decisions.

Each view owns a separate runtime. This deliberately avoids:

- a host-created `embedded_context`;
- `get_or_create_runtime()` and cross-plugin reference counting;
- advancing a shared clock once for every plugin in one host frame;
- shared shortcut, timer or animation state between unrelated plugins;
- runtime lifetime depending on DLL load order.

GPU device state is different from runtime state. Several views rendering
sequentially through the same native GL context should reuse one internal
Ganesh device when required by Skia. That cache lives entirely inside the
shared `circle-core` library, is keyed by native context identity and owner
thread, and exposes no singleton to plugins. Phase 0 must verify whether a
single shared `GrDirectContext` is required; creating several Ganesh contexts
for one native GL context must not be assumed safe.

Native plugin builds must dynamically link the same `circle-core` library.
Bundling a private static Circle copy into every plugin is outside the supported
multi-plugin deployment because it duplicates GPU registries and backend
global state.

Font resources need a more selective sharing rule than runtimes. Creating a
complete independent font database for every plugin would duplicate system
font discovery and typeface data, while sharing the complete mutable database
would leak plugin registrations between unrelated views. Introduce an
internal, thread-safe shared font repository for immutable built-in data,
system font-manager access and safe reusable typefaces. Each runtime keeps a
private overlay containing plugin-added fonts, its emergency-family choice and
view-specific cache entries. A font registered by plugin A must not become
visible to plugin B unless a future explicit sharing API requests that.

## 7. Multiple runtimes on one thread

The current `runtime` remains current for its entire lifetime and rejects a
second runtime on the same thread. That rule must be replaced for embedded
views.

Introduce a nestable activation scope owned by `circle-core`:

```cpp
class runtime_activation
{
public:
    explicit runtime_activation(runtime& value);
    ~runtime_activation();

private:
    runtime* previous_{};
};
```

Construction pushes the selected runtime into a thread-local active slot;
destruction restores the previous runtime even after exceptions. It must allow
this sequence:

```text
activate A
  handle event in A
    callback enters B
      activate B
      update B
    restore A
restore previous runtime
```

An `embedded_view` activates its runtime around:

- content construction;
- synchronous event delivery;
- posted-event draining;
- timer and animation advancement;
- property work that requires runtime services;
- polish, layout and rendering;
- scene and item destruction.

Activation is a construction and compatibility mechanism, not the source of
truth for an attached object. Before the facade is considered safe, ambient
runtime reads must be removed from behavior that can run after an object has
been associated with a scene:

- text layout and control painting obtain font services from the owning scene
  or frame graphics context;
- text editing resolves platform/runtime services from the associated scene;
- timers and animations retain the explicit runtime selected at construction;
- attached items resolve services from their scene/view association;
- scene construction in the embedded path always receives a runtime
  explicitly;
- `runtime::current()` remains only a compatibility/construction fallback for
  the Circle-owned application and genuinely unattached objects.

This is a mandatory Phase 1 migration, not a best-effort cleanup. Code such as
a property binding or plugin callback may mutate view A while view B happens to
be active, and view A must still use A's runtime and font overlay. `invoke()`
cannot be required around normal mutations of already attached objects.

A standalone object created during such a mutation has no owner from which
Circle could infer a runtime. Runtime-dependent types therefore need explicit
owner-aware construction (for example, a `runtime&` obtained from
`item::scene()->runtime_service()`) in addition to their compatibility
constructors. Timers and animations select and retain their runtime/driver at
construction; starting them later never consults `runtime::current()`.
`make_content()` and `invoke()` remain conveniences only for construction
that genuinely has no associated item or scene.

The Circle-owned `application` may keep a long-lived activation guard to
preserve the ordinary `application app; make_ptr<...>(); app.exec();` workflow.
An embedded view temporarily overrides that active runtime and restores it.

## 8. Frame lifecycle without an injected scheduler

The host already provides a frame cadence. The facade uses it directly:

```text
host on_update(dt)
  -> activate this view's runtime
  -> drain posted events
  -> advance timers and animations by dt
  -> leave resulting dirty state pending

host on_render()
  -> validate the current GL context
  -> discover the current framebuffer and viewport
  -> preserve state or enter the opted-in host-resets policy
  -> polish and render the view
  -> submit Circle/Skia work
  -> restore state when the preserve policy is selected
  -> host presents later
```

`render()` renders whenever the host asks. It must not skip a clean scene by
default because an external engine may clear or recreate its target every
frame. `update_pending()` remains an optional optimization hint for hosts that
preserve the previous framebuffer contents, but correct integration never
depends on observing a dirty signal.

The following current concepts are therefore private implementation details in
embedded mode:

- `runtime::wake_requested`;
- `runtime::next_timer`;
- `runtime::continuous_render_changed`;
- `scene::update_requested`;
- `render_if_needed()`.

They remain useful for Circle-owned windows and advanced reactive hosts, but a
basic embedded plugin does not connect any of them.

## 9. Current-context OpenGL backend

The mandatory path must not require `make_current`, `get_proc_address`,
`save_state`, `restore_state` or presentation callbacks from the host. Circle
performs the work internally under the minimal host contract.

### 9.1 Initialization

While the host context is current, `initialize_opengl(context_identity)`:

1. records the opaque identity and owner thread;
2. verifies that a supported desktop GL or OpenGL ES context is current;
3. determines the API/version from the current context;
4. resolves procedures with Circle's native platform resolver;
5. acquires or creates the internal GPU device for the context identity;
6. creates no window, SDL renderer, swapchain or presentation object.

The native resolver must cover the supported platform combinations explicitly
using Skia's platform factories: `GrGLInterfaces::MakeWin()` on Windows,
`MakeGLX()` or `MakeEGL()` on Linux, and `MakeMac()` on macOS. Linux backend
selection must be derived from the current context and validated rather than
guessed from the presence of libraries.
If automatic procedure resolution cannot be made reliable for one combination,
that combination is unsupported in the mandatory API rather than silently
falling back to a callback descriptor. The existing advanced descriptor
remains available for hosts with custom loading/current-context rules, but it
cannot be necessary for the target `custom_view` integration.

### 9.2 Per-frame target discovery

`render()` queries the current framebuffer binding, viewport, sample count and
stencil metadata. It wraps that destination only for the duration of the frame
or reuses a cached surface when all metadata is unchanged. A framebuffer change
does not require the plugin to construct a new Circle target.

The logical size comes from `set_size()`. Physical target size and DPR must be
validated against the current framebuffer/viewport. Mismatches return a clear
error instead of stretching silently.

### 9.3 State isolation

The state policy is selected once in `embedded_view_options`:

- `preserve` captures and restores draw/read framebuffer bindings, viewport,
  scissor box and enable, blend enable/equations/functions/color, stencil
  enable and separate front/back functions, references, value/write masks and
  operations, the active texture unit, current program and vertex array,
  pack/unpack alignment, row length and skipped rows/pixels, and the color
  write mask. The guard restores this state even when rendering throws.
  Capturing the contract performs 40 `glGet*`/`glIsEnabled` calls per render.
- `host_resets` avoids the preservation queries. Circle resets Ganesh's own
  backend assumptions before drawing, but GL state after `render()` is
  intentionally unspecified. This mode is valid only when the host already
  rebuilds graphics state after plugin callbacks.

The preservation test seeds non-default state, renders through the facade and
compares every value in this contract. The fast-path test verifies that a
`host_resets` view sharing the same device does not execute the preservation
queries. Texture and sampler bindings are intentionally outside the preserved
contract: hosts choosing `preserve` must bind resources needed by subsequent
work after the callback, while hosts needing the lowest callback overhead use
`host_resets` and rebuild all state. The measured query count is a deterministic
API-call count, not a GPU timing claim; driver cost remains platform-specific.

The implementation resets Ganesh's backend state before and after Circle work.
It flushes/submits but never swaps buffers.

### 9.4 Context replacement and destruction

Calling `initialize_opengl()` with a new identity abandons resources associated
with the old context and creates a new device generation. Layer and effect
caches use that generation and cannot be reused accidentally.

`abandon_context()` is safe without a current context and performs no GL calls.
If the matching context is current during normal destruction, Circle releases
resources eagerly; otherwise it abandons them and relies on host context
destruction for driver cleanup. The facade must never call a stale host
callback or dereference plugin code during shutdown.

## 10. Input and optional platform services

The plugin always translates its host event directly into a complete Circle
payload:

```text
Godot/Qt/custom event -> plugin translator -> circle::event -> embedded_view
```

No SDL event is constructed and no SDL queue is polled. Direct dispatch is the
default because it preserves ordering and returns whether Circle accepted the
event. `post_event()` is optional for a producer that cannot call the view on
its owner thread. Its queue is private to the view, owns string payloads and is
drained by `update()`.

The existing Circle event types remain the canonical boundary. The facade
forwards them to its private scene routing implementation. Pointer IDs and
logical coordinates remain stable for a gesture; focus loss maps to
`cancel_pointer_sequence()`.

Cursor selection, clipboard access, text-input activation and IME candidate
placement cannot be implemented if the host exposes no such operations. The
basic view therefore uses harmless no-ops. A plugin that can access these host
features may install optional per-view services:

```cpp
struct embedded_platform_services
{
    std::function<void(cursor_shape)> set_cursor;
    std::function<void(bool)> set_text_input_active;
    std::function<void(rect)> set_input_method_area;
    std::function<std::string()> read_clipboard;
    std::function<void(std::string_view)> write_clipboard;
};
```

These callbacks are not an integration-layer requirement and are never used
for polling, timing, rendering or presentation. The view clears them before
plugin unload.

## 11. Implementation phases

Each phase is independently reviewable and ends with passing tests. The status
boxes describe future work, not the state of the current low-level external
rendering implementation.

The order is intentional and gated. Phase 0 must prove that the no-callback GL
contract is viable before the public facade is merged. Phase 1 must make
multiple runtimes correct before `embedded_view` can claim multi-plugin
support. Each phase should be delivered as one or more cohesive commits and
must satisfy its exit criterion before work depending on it is treated as
complete. A failed Phase 0 assumption requires revising this plan explicitly;
it must not silently add another mandatory host callback.

### Phase 0 - Prove the minimal graphics contract

**Build prerequisite completed (2026-10-02):** the Linux Skia package now exports
both `GrGLInterfaces::MakeGLX()` and `MakeEGL()`. `build_skia.sh` keeps GLX as
the native X11 interface and additionally compiles and links the EGL interface.
Runtime GLX-versus-EGL detection remains Phase 0 work; no mandatory host callback
has been added as a workaround.

- [x] Build a throwaway current-context prototype without public API changes.
- [x] Create a Ganesh interface with `MakeWin()`, `MakeGLX()`, `MakeEGL()`
      and `MakeMac()` from a current host context without SDL window
      ownership; define how GLX versus EGL is detected on Linux.
- [x] Query and wrap the current default and nonzero framebuffer.
- [x] Prove that the prototype can construct and refresh the existing
      `external_opengl_device` and `external_opengl_target` rather than
      introducing another target implementation.
- [x] Verify whether multiple views on one native context must share one
      `GrDirectContext`; implement the internal registry if required.
- [x] Enumerate and test the GL state changed by the existing render path.
- [x] Prototype both `preserve` and `host_resets`, measure preservation
      queries and document the exact contract of each policy.
- [x] Determine whether an offset viewport can be supported correctly; keep it
      an explicit limitation if attachment dimensions cannot be recovered.
- [x] Demonstrate context abandonment without calling into a dead context.

Exit criterion: two independent prototype views render alternately into one
host-owned context through the existing target/device layer, with both GL state
policies behaving according to their documented contracts.

### Phase 1 - Make runtime ownership explicit

- [x] Replace the one-live-runtime-per-thread guard with a nestable activation
      mechanism.
- [x] Keep runtime ownership and operations thread-affine.
- [x] Activate the correct runtime around timers, animations, input, polish,
      rendering and destruction.
- [x] Inventory every `runtime::current()` read in core, controls, text,
      timers and animations and classify it as construction fallback or
      associated-object behavior.
- [x] Remove ambient runtime lookup from all associated-object behavior; pass
      runtime and font services through scene ownership, frame state or a
      retained explicit reference.
- [x] Add or complete explicit-owner constructors for timers, animations and
      any other standalone runtime-dependent object; ensure later operations
      never reselect a runtime from thread-local state.
      Timers and animations retain the explicit or construction-time runtime;
      starting them later never consults the active runtime.
- [x] Split font storage into a shared immutable/system repository and a
      per-runtime mutable overlay without changing font lookup semantics.
- [x] Add tests for two live runtimes on one thread, nested activation,
      exception restoration and arbitrary destruction order.
- [x] Mutate and evaluate objects belonging to view A while runtime B is active
      and while no activation exists; verify that A's runtime is always used.
- [x] Verify that plugin-local font registration does not leak to another
      runtime while shared system resources are reused.
- [x] Preserve the normal Circle-owned application workflow.

Exit criterion: two scenes with separate runtimes can animate at different
deltas on one thread without sharing timers, shortcuts or mutable font state,
and attached-object correctness no longer depends on the active runtime.

### Phase 2 - Add the single-object facade

- [x] Add `circle/embedded_view.hpp` with a pimpl boundary.
- [x] Make the implementation compose the existing runtime and scene classes,
      owning them and posted events in a lifetime-safe declaration order.
- [x] Keep scene traversal, input routing, frame preparation and rendering in
      their existing implementations; add no facade-specific equivalents.
- [x] Add `make_content()` and a scoped invocation mechanism for dynamic object
      construction.
- [x] Forward content, overlay, theme, focus cancellation and input methods
      without exposing the private scene.
- [x] Make `update(dt)` advance exactly one view runtime.
- [x] Make `render()` unconditional when requested by the host.

Exit criterion: a raster-backed unit test can build, update, input-test and
render a view using only `embedded_view` and item/control headers through an
internal raster test seam; no second scene or rendering path exists.

### Phase 3 - Add current-context OpenGL rendering

- [x] Implement the current-context convenience adapter proven in Phase 0 on
      top of the existing external OpenGL device and target.
- [x] Implement native current-context detection and procedure resolution.
- [x] Add the internal per-context GPU-device registry if Phase 0 requires it.
- [x] Discover the bound framebuffer and validated frame metadata in
      `render()`.
- [x] Implement the exception-safe `preserve` guard and the opt-in
      `host_resets` fast path.
- [x] Handle resize, DPR change, FBO replacement, context replacement and
      abandonment behind the facade.
- [x] Keep presentation exclusively in the host.

Exit criterion: the facade renders controls, text, layers and effects into
framebuffer 0 and a nonzero host FBO without any public render-target object or
host callback descriptor.

### Phase 4 - Complete input and services

- [x] Forward all neutral pointer, wheel, key, committed-text and IME events.
- [x] Preserve synchronous `accepted` propagation.
- [x] Add the owned, bounded per-view posted-event queue and overflow behavior.
- [x] Verify stable pointer routing and focus-loss cancellation.
- [x] Add optional cursor, clipboard and IME services with no-op defaults.
- [x] Ensure queued events targeting a destroyed view are discarded without
      invoking plugin code.

Exit criterion: two views receive interleaved input without cross-delivery, and
destroying either view leaves the other fully functional.

### Phase 5 - Validate real multi-plugin deployment

- [x] Add a small host test executable that loads two actual SO/DLL plugins
      through `dlopen`/`LoadLibrary`.
- [x] Have each plugin construct its own `embedded_view` on the same thread.
- [x] Render both views through the same native context and through separate
      FBOs.
- [x] Advance them with different deltas and verify independent animations and
      timers.
- [x] Unload plugin A while plugin B continues rendering.
- [x] Reload plugin A and verify that no stale callbacks, queued events, device
      entries or layer caches survive.
- [x] Verify context replacement while both plugins remain loaded.
- [x] Add a packaging test proving both plugins resolve the same shared
      `circle-core` image.

Exit criterion: no central Circle-aware host component exists in the test, and
the host interacts with both plugins exclusively through `custom_view`.

### Phase 6 - Document both integration levels

- [x] Rewrite `examples/external-sdl-host` as a generic host example using only
      `embedded_view`; SDL is merely the example host implementation.
- [x] Add a second minimal fake-host or Godot-style adapter example that
      demonstrates independent plugin ownership.
- [x] Make `embedded_view` the first and recommended API in external hosting
      documentation.
- [x] Keep the low-level runtime, scene, raster target and external-device API
      documented as the advanced path for capabilities absent from the facade.
- [x] Add a decision table that directs frame-driven current-GL hosts to the
      facade and reactive, CPU, offscreen or custom-loader hosts to the
      advanced API.
- [x] Document plugin-local versus shared font resources, dynamic linking,
      owner-thread rules and both GL state policies.
- [x] Convert the stable architectural content of the legacy implementation
      plan into an architecture/advanced-hosting reference and omit its
      historical status journal from the final user documentation.
- [x] Update the external-hosting and GPU skills to describe the facade and
      multi-plugin lifetime rules.

Exit criterion: the first complete documentation example contains no explicit
`runtime`, `scene`, `render_target`, external device or scheduler wiring.

### Phase 7 - Stabilize and consolidate

- [x] Remove only duplicate facade-specific glue, examples or documentation
      made obsolete during implementation; do not remove the advanced API.
- [x] Verify that the facade and advanced API use the same scene/target/device
      implementation and do not drift into parallel render paths.
- [x] Remove SDL event registration from windowless embedded initialization.
- [x] Audit exported symbols and headers so the facade exposes no accidental
      backend details while the deliberate advanced API remains available.
- [x] Record the new API, deployment rules and limitations in release notes;
      record breaking changes only if a separately approved change required
      them.

Exit criterion: there is one obvious default integration path, one explicitly
documented advanced path and one shared rendering implementation below both.

## 12. Verification matrix

| Area | Required verification |
| --- | --- |
| Runtime isolation | two live views on one thread, nested calls, mutations under the wrong/no activation, distinct clocks and timers |
| Fonts | shared immutable/system resources, isolated registrations and emergency-family settings |
| Input | pointer/key/wheel/text/IME, accepted propagation, focus loss, no cross-view delivery |
| Rendering | default FBO, nonzero FBO, resize, DPR, layers, effects, transparent/theme background |
| GL state | equality in `preserve`, documented unspecified state in `host_resets`, including exceptional paths |
| Context lifetime | replace, abandon, destroy current, destroy non-current |
| Plugin lifetime | load two, unload one, reload it, unload in reverse order |
| Scheduling | host only calls update/render; no Circle event-loop or scheduler callback |
| Advanced API | existing reactive, raster, offscreen, snapshot and explicit-context use cases remain green |
| Existing mode | Circle-owned SDL windows and native tests remain functional |
| Headless | raster tests run with `CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy` |
| Browser | existing raster/OpenGL WASM smoke tests remain green; borrowed WebGL stays unsupported |

## 13. Completion criteria

The redesign is complete only when all of the following are true:

1. A host unaware of Circle can load several independently built plugins that
   each implement `custom_view` with a private `circle::embedded_view`.
2. The host does not create, receive or schedule a Circle object.
3. Each plugin can be loaded, unloaded and reloaded without affecting other
   Circle plugins.
4. Plugin code does not call `SDL_PollEvent()` and does not create an SDL
   window, Circle runtime, scene, render target or external GL device directly.
5. The only mandatory platform work in the plugin is translating host events
   to Circle events and forwarding the five host lifecycle calls.
6. Two views on the same thread may use independent time deltas safely.
7. Circle restores host GL state in the default `preserve` mode, honors the
   documented `host_resets` mode, never presents the host framebuffer and
   never invokes code from an unloaded plugin.
8. Controls, text, timers, animations, layers and effects behave the same as in
   a Circle-owned window within the capabilities exposed by the host.
9. Existing low-level external hosting remains functional and documented for
   reactive scheduling, CPU/offscreen targets, snapshots and custom GL
   context callbacks.

This plan deliberately optimizes for the common plugin integration. The
internal renderer may still separate scene state, target acquisition and GPU
device ownership, but those concepts are no longer part of the integrator's
mental model.
