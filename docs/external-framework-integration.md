# Integrating Circle with an external framework

This is the advanced hosting companion to the [user guide](user-guide.md).
For contributor internals, see [Architecture](architecture.md); unsupported
integrations and future work are tracked in [Roadmap](roadmap.md).

For a frame-driven native OpenGL/OpenGL ES host, the recommended API is one
`circle::embedded_view` owned by each plugin view. The host keeps ownership of
the window, current context, event loop, framebuffer and presentation. It does
not create or schedule any Circle object.

Retain the owning ptr returned by make_content(). Use view.invoke(...) for
additional user construction/configuration that relies on an active runtime;
facade lifecycle and input calls activate their own view runtime automatically.

The complete facade-first reference is
[`examples/external-sdl-host`](../examples/external-sdl-host/README.md). SDL is
only the example host; Qt, Godot and custom engines use the same lifecycle.

## Recommended frame-driven facade

```cpp
circle::embedded_view view;

void init(void* current_context) {
    view.initialize_opengl(current_context);
    root = view.make_content<plugin_ui>();
}
void resize(int width, int height, float dpr) {
    view.set_size(width, height, dpr);
}
void update(float seconds) {
    view.update(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::duration<float>{seconds}));
}
void render() { view.render(); } // host swaps or composites afterwards
```

All lifecycle calls, synchronous input and rendering are serialized on the
view owner thread. The supplied context is current during initialization and
rendering. Before `render()`, bind the destination FBO and a zero-origin
viewport whose physical size equals logical size times DPR.

`handle_event()` synchronously preserves `accepted`. `post_event()` owns the
neutral event and drains it during the next `update()`; the per-view capacity
defaults to 256 and overflow rejects the newest event. Optional
[platform services](#platform-services) bridge cursor, clipboard, IME, file dialog and
drag operations; missing functions are harmless no-ops.

### Which API should I use?

| Host requirement | API |
| --- | --- |
| Current native GL/GLES context and frame callbacks | `embedded_view` (recommended) |
| CPU framebuffer, snapshots or offscreen rendering | explicit `runtime` + `scene` + `raster_target` |
| Custom GL loader/current-context callbacks or reactive scheduling | explicit `external_opengl_device` + target |
| Circle owns the SDL window and loop | `application` + `window` |

The default `preserve` GL policy restores framebuffer, viewport/scissor,
blend/stencil, active texture, program/VAO, pixel-store and color-mask state.
It performs 40 state queries per render. `host_resets` skips those queries and
leaves GL state unspecified; use it only when the engine rebuilds all state.

Each view owns mutable font registrations, timers, animations and queued input.
System and built-in font resources are immutable and shared. Independently
loaded plugins must resolve the same shared `circle-core` library image; do not
statically embed a separate Circle copy into every plugin. Public compiled APIs
use `CIRCLE_API`; consumers receive DLL imports automatically on Windows. Do not
set `CIRCLE_BUILDING_LIBRARY` or `CIRCLE_STATIC` in a plugin. Internal renderer
symbols are hidden; include public headers and link `circle::core`.
See [export architecture](architecture.md#shared-library-exports) for the ABI audit, and
[plugins in shared libraries](user-guide.md#plugins-in-shared-libraries) for libraries that
add items to the scene of the program instead.
Destroy a plugin
view before unloading its module, and call `abandon_context()` when a context
is lost before it can be made current again. Also call it before you destroy the
context and create another for the same view: a driver can give the new context
the address of the old one, and Circle could not tell them apart. Textures you
kept from a replaced or abandoned context are safe to destroy but read as empty.

## Advanced explicit integration

The lower-level API remains supported for CPU, offscreen, custom-loader and
reactive hosts. The reference below consolidates the stable architecture from
the legacy implementation plan; its historical milestone journal is not part
of the user contract.

### Architecture and class relationships

```mermaid
classDiagram
    class runtime {
        +advance(delta)
        +state()
        +wake_requested
        +continuous_render_changed
    }
    class application
    class scene {
        +content_item()
        +overlay()
        +update_requested
        +render_if_needed(target)
        +send_*_event(event)
    }
    class window
    class item
    class scene_content_item
    class render_target
    class raster_target
    class texture_target
    class external_opengl_target
    class external_opengl_device
    class host_scene
    class HostFramework

    runtime <|-- application
    scene <|-- window
    scene <|-- host_scene
    item <|-- scene_content_item
    render_target <|-- raster_target
    render_target <|-- texture_target
    render_target <|-- external_opengl_target

    scene *-- scene_content_item : root/content/overlay
    scene ..> runtime : uses
    scene ..> render_target : renders into
    external_opengl_target o-- external_opengl_device : same GL device
    HostFramework *-- host_scene
    HostFramework *-- external_opengl_device : owns native context
    HostFramework *-- external_opengl_target : supplies FBO
```

`application` and `window` remain the convenience path for an ordinary
Circle application. Advanced embedded code uses `runtime`, `scene`, and one of the
render targets. A host-specific advanced scene subclass only forwards cursor and text
input services; rendering and input routing remain in `scene`.

The frame flow is:

```mermaid
sequenceDiagram
    participant H as Host event loop
    participant R as circle::runtime
    participant S as circle::scene
    participant T as render_target
    participant G as Host GL/CPU target

    S-->>H: update_requested
    R-->>H: wake_requested / continuous demand
    H->>R: advance(elapsed)
    H->>S: send_*_event(...)
    H->>S: render_if_needed(T)
    S->>T: begin_frame()
    T->>G: activate and acquire
    S->>T: draw one shared item/effect path
    T->>G: submit
    T-->>S: end_frame()
    H->>G: present (host-owned)
```

### Choose the explicit integration mode

| Mode | Target | Copies | Host responsibilities |
| --- | --- | --- | --- |
| CPU | `raster_target` | host may upload/copy pixels | buffer lifetime and presentation |
| Circle-owned GPU | `texture_target` | opaque Circle texture | normally useful inside Circle |
| Host GPU | `external_opengl_target` | direct render to host FBO | context/FBO/presentation/state/loss |

Direct GPU embedding currently supports native desktop OpenGL and OpenGL ES.
Borrowed WebGL contexts, Vulkan, Metal and Direct3D are not supported.

## 1. Create the runtime and scene

Create a runtime for each independently owned Circle object graph on the thread
that will mutate, feed and render it. Multiple runtimes may coexist on that
thread; runtime_activation temporarily selects one for compatibility constructors.
It initializes Circle fonts, timers and the manual
animation driver, but it does not initialize SDL and does not own a native
event loop.

```cpp
circle::runtime runtime;
circle::runtime_activation activation{runtime};
circle::scene scene{runtime, logical_width, logical_height};
```

Circle objects must be destroyed before their runtime. Operations on the scene,
runtime and external GL device are thread-affine and reject calls from another
thread.

### Platform services

Cursor, clipboard, input method, file dialogs and operating-system drags are functions
of one `platform_services` value, the same for a `scene` and an `embedded_view`:

```cpp
#include <circle/platform_services.hpp>

circle::platform_services services;
services.set_cursor = [&](circle::cursor_shape shape) { host.set_cursor(shape); };
services.start_text_input = [&](circle::input_method_hints) {
    host.start_text_input();
};
services.stop_text_input = [&] { host.stop_text_input(); };
services.set_text_input_area = [&](circle::rect area) {
    host.set_ime_candidate_area(area);
};
services.read_clipboard = [&] { return host.clipboard_text(); };
services.write_clipboard = [&](std::string_view text) {
    host.set_clipboard_text(text);
};
scene.set_platform_services(std::move(services));
```

Every function is optional; without one the scene does nothing in its place. Functions
are called on the owner thread and not any more once the destruction of the scene
begins. `set_platform_services()` replaces all of them, so to change one service of a
`window`, copy `platform_services()`, change the copy and set it.

A host whose clipboard answers later sets `request_clipboard` and calls its argument
once, on the owner thread. With `read_clipboard` as well, Ctrl+V reads at once and
only the Paste command of the context menu makes the request.

The text-input area is in logical scene coordinates. Built-in `text_input`
renders UTF-8 preedit text, its selection and composing caret. After polish on
each presentation frame the scene reads the focused item's
`item::input_method_area()` and calls `set_text_input_area` only when the
rectangle changed. Snapshot and layer/source capture do not call host IME
services. Set the clipboard functions as well if
copy and paste must work without an SDL window.

For input methods that need context (prediction, autocorrect, mobile
keyboards), set `platform_services::set_input_method_state`. It is called with every
changed `scene::input_method_query()` result: `enabled`, `hints`, the caret
rectangle, a bounded UTF-8 `surrounding_text` window (empty for password
fields) and UTF-16 `cursor_position`/`anchor_position` within it — the data of
Qt's `QInputMethodQueryEvent`. Commits may replace surrounding text: set
`text_input_event::replacement_start` (relative to the cursor, in UTF-16
units, negative before it) and `replacement_length`. Report an on-screen
keyboard with `scene::set_input_panel_state(visible, rectangle)` (or
`embedded_view::set_input_panel_state`); applications read it through the
read-only `input_panel_visible` and `input_panel_rectangle` scene properties.

Hosts that can run operating-system drags set
`platform_services::start_drag`; it receives the MIME data, supported
and proposed actions and the hot spot of a `drag_type = automatic` Drag and
returns the final drop action (or nothing to let Circle drag internally).

Hosts whose loop sleeps until the next event should call
`runtime::set_background_wake()` with a thread-safe function that wakes it
(for example posting a host event); worker threads call it when background
work such as asynchronous image decoding finishes, and the next `advance()` or
`embedded_view::update()` runs the completion.

## 2. Drive Circle from the host loop

Three notifications matter:

- `scene::update_requested`: coalesced clean-to-dirty transition;
- `runtime::wake_requested`: a timer or animation changed the next deadline;
- `runtime::continuous_render_changed`: start or stop frame-paced ticking.

Advance the runtime with the real elapsed duration at any clock precision;
the runtime keeps the sub-millisecond remainder itself. `state().next_timer`
tells a blocking host loop how long it may sleep. `continuous_frames` means
the host should tick at its display cadence.

```cpp
bool frame_requested = true;

scene.update_requested.connect([&] { frame_requested = true; });
runtime.wake_requested.connect([&] { host.wake_event_loop(); });
runtime.continuous_render_changed.connect(
    [&](bool active) { host.set_frame_callback_enabled(active); });

void host_tick(std::chrono::steady_clock::duration elapsed)
{
    const auto state = runtime.advance(elapsed);
    if (state.continuous_frames)
        frame_requested = true;

    if (frame_requested)
    {
        frame_requested = false;
        if (scene.render_if_needed(target) == circle::render_result::rendered)
            host.present();
    }

    host.set_next_timeout(runtime.state().next_timer);
}
```

`render_if_needed()` skips a clean scene. `render()` forces a frame.
Unavailable targets and failed frame acquisition leave the scene dirty.
Mutations during a frame schedule another frame. Presentation is never
performed by an external target.

Animations created under this runtime use its manual driver automatically.
Circle timers are deterministic runtime deadlines and do not post private SDL
events. Features that need unconditional frames can retain the RAII token from
`runtime::request_continuous_frames()`.

## 3. Deliver input

Framework adapters translate native events into Circle-owned payloads and call:

- `send_pointer_event()` for mouse, touch and pen;
- `send_wheel_event()`;
- `send_key_event()`;
- `send_text_input_event()` for committed UTF-8;
- `send_input_method_event()` for UTF-8 preedit/composition.

On macOS set `key_modifiers::control` for the Command key and `meta` for Control, as Qt
reports them. Shortcuts and editors expect that; the SDL adapter does it for you.

Positions and `wheel_event::pixel_delta` use logical scene units.
`wheel_event::angle_delta` is a count of platform-independent scroll steps,
not degrees and not Qt's 1/8-degree `angleDelta`; leave `pixel_delta` at zero
when the platform does not provide precise scrolling. Event timestamps are
monotonic nanoseconds in the host clock domain, or zero when unavailable.

`pointer_event::button` is the changed button and `buttons` is the complete
post-event state. Set `click_count` on presses from the host's own
double-click detection (Qt: 2 for `MouseButtonDblClick`) so text selection
honors the platform's double-click interval; zero means a single press. Map host key values to the named `key_code` members and
put the typed character in `key_event::text`; the
numeric representation is not a cross-framework casting contract. `scancode`
is an optional host physical-key identifier and Circle does not interpret it.

Every device and pointer ID has its own press-to-release sequence, so several
fingers can press different items at once. Keep the ID and device stable from
press through release/cancel. An item or handler already used by one pointer is
not offered to another. If the host can lose the end of a gesture (focus loss, a
dropped release), call `scene::cancel_pointer_sequence()`, which cancels every
active sequence. All mutable send
methods copy `accepted` back to the caller. A grabbed pointer handler counts as
consumption, and wheel routing stops at the first accepting item.

```cpp
circle::pointer_event event;
event.type = circle::pointer_event_type::press;
event.device = circle::pointer_device_type::mouse;
event.position = {logical_x, logical_y};
event.button = circle::mouse_button::left;
event.buttons = circle::mouse_buttons::left;
scene.send_pointer_event(event);
```

An SDL host may include the optional
`<circle/sdl_input_adapter.hpp>` and call
`send_sdl_input_event(scene, event)`; its result says whether Circle consumed
the translated event. This entry point reconstructs held mouse buttons in event
order for each scene/device. The standalone `to_circle_event()` converter is
stateless and reads SDL's current mouse cache for a button event. Other frameworks
do not need SDL headers or SDL initialization. The SDL adapter drops synthetic mouse events
generated from touch and pen input so that one physical action is delivered
once. Resize, expose and display-scale events remain host lifecycle events; the
input adapter deliberately does not resize targets.

## 4. CPU framebuffer integration

Circle may own the CPU pixels:

```cpp
circle::raster_target target{logical_width, logical_height, dpr};
```

or wrap host-owned writable memory:

```cpp
std::vector<std::byte> pixels(row_bytes * pixel_height);
circle::raster_target target{pixels.data(), pixel_width, pixel_height,
                             row_bytes, dpr};
```

The format is premultiplied RGBA8888. The buffer must stay alive until the
target is destroyed. On resize, recreate an owned target or update the host
buffer and its wrapping target as documented by the API. The host uploads or
presents the pixels only after a `rendered` result.

`texture_target` is different: it creates a GPU surface using Circle's owned
SDL/OpenGL device and therefore requires the SDL video subsystem to have been
initialized (normally by `application`). In a windowless non-SDL host, use
`raster_target` or `external_opengl_target`. Construction fails with a clear
exception when SDL video is unavailable; it never silently falls back to CPU.

`scene::snapshot()` produces a CPU-backed texture through the same drawing
path, but it is observational: it neither consumes a pending presentation nor
emits `frame_rendered`. `window::snapshot()` follows the same rule. A busy
recursive snapshot throws. Fractional logical scene dimensions are rounded up
for the snapshot's logical allocation before DPR is applied.

## 5. Host-owned OpenGL framebuffer

The host creates and owns its native window/drawable, GL context, framebuffer
attachments and swapchain. It then describes context operations:

```cpp
circle::external_opengl_context_descriptor context;
context.user_data = &host;
context.make_current = &make_current;
context.get_proc_address = &get_proc_address;
context.is_valid = &context_is_valid;       // optional
context.clear_current = &clear_current;     // optional
context.submit = &flush_circle_work;        // optional
context.save_state = &save_host_gl_state;   // optional, paired
context.restore_state = &restore_host_gl_state;
context.api = circle::external_opengl_api::desktop; // or es
context.identity = stable_context_identity;
context.renderer_name = "host renderer";

circle::external_opengl_device device{context};
```

`make_current` and `get_proc_address` are required. Save and restore must
either both be present or both be absent. Callbacks run synchronously on the
owner thread and must not throw. Circle never destroys the host context and
does not swap host buffers.

`renderer_name` is optional. When omitted Circle queries `GL_RENDERER` through
`get_proc_address`; if no reliable name is available, hardware acceleration is
reported as unknown/false instead of guessed true.

Describe the current draw framebuffer separately:

```cpp
circle::external_opengl_framebuffer framebuffer;
framebuffer.framebuffer = host_fbo;
framebuffer.pixel_width = pixel_width;
framebuffer.pixel_height = pixel_height;
framebuffer.device_pixel_ratio = dpr;
framebuffer.sample_count = samples;
framebuffer.stencil_bits = stencil_bits;
framebuffer.origin = circle::external_opengl_origin::bottom_left;

circle::external_opengl_target target{device, framebuffer};
```

The initial contract accepts RGBA8. Dimensions and DPR are validated; unsupported
metadata fails explicitly instead of falling back to raster. FBO 0 and nonzero
FBOs are both supported. Layers, source captures and effects allocate compatible
Ganesh intermediates on this same borrowed device.

Before Circle draws, the target makes the context current, calls
`save_state`, resets Ganesh's GL assumptions and binds/wraps the supplied FBO.
After submission it resets Ganesh state, calls `restore_state`, and optionally
clears the current context. The host's callbacks must preserve every GL state
value its own renderer relies on. The reference adapter demonstrates
framebuffer, viewport, scissor, blend, scissor-test and stencil-test state; a
larger renderer may have a wider state contract.

The explicit synchronous `target.read_pixels()` is for diagnostics/export.
Normal presentation does not read pixels back.

## Resize and DPR changes

The host is the source of truth. On a drawable change, update all three values
together before the next frame:

```cpp
scene.width = logical_width;
scene.height = logical_height;
target.set_framebuffer({fbo, pixel_width, pixel_height, dpr,
                        samples, stencil_bits});
scene.request_update();
```

Do not put physical pixel dimensions into the scene. Input and IME geometry
remain logical; the target DPR applies the logical-to-physical transform.

## Context loss and shutdown

When the host knows the context is lost or is about to destroy it:

```cpp
device.invalidate();
```

After invalidation, targets report unavailable and rendering leaves the scene
pending. Recreate the external device and target for a replacement native
context; the new device identity prevents reuse of incompatible layer/effect
caches. Destroying or move-assigning the device wrapper also invalidates its
shared internal device, so targets and cached textures cannot invoke host
callbacks later. Destroy the wrapper on its owner thread while its callback
`user_data` is alive. Destruction on any other thread cannot touch the
single-owner Ganesh context safely, so it terminates with a diagnostic.

The supported shutdown order is:

1. stop the host from issuing new frame and input callbacks;
2. destroy animations/timers and the scene/item tree;
3. call `device.invalidate()` while the host context can still be current;
4. destroy external targets and any Circle textures using the device;
5. destroy the Circle device wrapper (its invalidation is idempotent);
6. destroy the host FBO/context/window;
7. destroy the Circle runtime.

The reference example follows this order through declaration order and an
explicit invalidation. A host-first shutdown is supported only after
`invalidate()`; Circle will abandon rather than destroy the foreign context.

## Public boundary and current limitations

Adapters use installed public headers and the exported `circle::core` target.
The SDL input helper is optional. A custom subclass of `render_target` still
gets a `gfx::context` in protected frame hooks and can set its canvas and scale,
but not a GPU device, so it cannot adopt another GPU backend. Use
`raster_target` or `external_opengl_target`.

Current deliberate limits:

- each object graph belongs to one runtime; multiple isolated runtimes may share
  a thread, with runtime_activation selecting constructor context;
- single-threaded mutation, input, rendering and GPU destruction;
- pointer handlers follow one point each; there are no multi-point gestures such
  as pinch;
- Circle does not create the host frame callback, wake primitive or presentation
  step; the external framework owns all three;
- native OpenGL/OpenGL ES only for borrowed GPU contexts;
- direct rendering to a host FBO, but no exported native Circle texture handle;
- host GL-state preservation is defined by the supplied paired callbacks;
- `texture_target` uses Circle's SDL/OpenGL device and is unavailable to a
  windowless host that has not initialized SDL video;
- no adoption of an existing native window object by `circle::window`;
- no Circle-owned presentation for external targets;
- no borrowed browser WebGL context;
- no Vulkan, Metal or Direct3D adapter.

These limits do not block an external framework integration: the framework
keeps its window and event loop, supplies either CPU memory or an FBO, forwards
events/services, advances `runtime`, and presents the completed frame.
