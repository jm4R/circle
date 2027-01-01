# Circle architecture

This document is for contributors changing the library. For application-facing
construction and API usage, read the [user guide](user-guide.md). Compatibility
rules and porting examples live in the [QML guide](qml-guide.md); missing features
and unresolved decisions have one current home in [Roadmap](roadmap.md).

## Contents

- [Subsystem boundaries](#subsystem-boundaries)
- [Reactive core](#reactive-core)
- [Tree lifecycle](#object-ownership-and-tree-lifecycle)
- [Polish and layout](#deferred-polish-and-layout)
- [Runtime and scheduling](#runtime-and-scheduling)
- [Scene frame algorithm](#scene-frame-algorithm)
- [Rendering hooks](#rendering-hooks-and-transforms)
- [Layer/effect caches](#layers-and-effect-caches)
- [Backends and GPU devices](#backends-devices-and-dpr)
- [Input](#input-routing)
- [Accessibility](#accessibility-semantics)
- [Text](#text-implementation)
- [Animation and publication ownership](#animation-behavior-and-transitions)
- [DSL implementation](#declarative-macro-implementation)
- [Control composition](#themes-and-composed-controls)
- [Contributor workflow](#contributor-workflow-and-source-map)

## Subsystem boundaries

```text
runtime                         platform-neutral clock and per-graph services
 └─ application                 SDL initialization, events and scheduler

scene                           tree, focus, input, polish, invalidation
 └─ window                      SDL native window and presentation target

scene → render_target           one frame algorithm, different destinations
          ├─ raster_target      owned/borrowed CPU pixels
          ├─ texture_target     Circle-owned GPU surface
          └─ external_opengl_target   host-owned native GL/GLES FBO

scene private root
 ├─ content_item                application tree
 └─ overlay                     popups; drawn last, hit-tested first
```

Application does not own its windows; Scene does not require an SDL window.
Core items and controls use item::scene() for host services. item::window()
is a convenience query returning null for offscreen, unattached and externally
hosted trees. Do not gate scene behavior on window() being non-null.

Everything a scene needs from its host goes through one `platform_services` value of
optional functions. Window fills it with SDL calls, other hosts with their own. Scene
clears it when its destruction begins, so teardown never calls into the host.

EmbeddedView composes the same runtime/scene/target machinery. It is a facade,
not another renderer or object model. Its public integration contract, input
payloads, GL-state policies and shutdown examples live in the
[external integration guide](external-framework-integration.md).

## Reactive core

The external header-only reactive-cpp dependency supplies `property<T>`,
`ptr<T>`/`tracking_ptr<T>`, signals and binding providers. Circle objects are
noncopyable and nonmovable; property movement is a separate dependency feature.

### Read-only property views

Use `readonly_property<T, Owner>` for derived state owned by a single
class. The field stores the value and only `Owner` can call `set()`. When
subclasses need to publish changes, expose a protected operation on the base
class, such as `control::set_hovered()`.

Use a `property_view<T>` over an existing writer when two APIs share storage
or publication needs direct access to signals. For example, `control` exposes
a read-only view of `pressed_` while Slider and ScrollBar expose the same
property as writable. MouseArea coordinates notifications for `pressed` and
`contains_press` during reentrant pointer events. Direct reads through a view
require its source to remain alive at the same address.

Accessors intended for direct use in `BIND` or `BIND_EQ` must return lvalues.
Both `behavior::running()` and `behavior::target_value()` return references to
views stored in the behavior's state. This keeps the underlying writer types
out of the public signatures and supports `BIND_EQ(b.target_value())`.

Notification proxies connect directly to the original signal rather than
re-emitting, preserving the two-phase notification order. They pass a temporary
const view of the actual notifying writer to callbacks. This also permits a
subscription to outlive the original view object without capturing its address.
`is_any_signal` and `detail::deref_impl` adaptations integrate with reactive-cpp's
observer and binding protocol. Explicit property dependencies use `property_ref`
to follow a moved writer. Objects captured by a callable passed to `make_binding`
receive no such tracking. The reactive-cpp suite covers the writer lifetime rules.

Immediate `connect()` tracks destruction and movement while the initial callback
runs, then subscribes only if the writer survived. It does not dereference the
original view after that callback. Ordinary signal subscriptions and bindings
still use explicit/scoped connection ownership. `item::redraw_on` accepts both
writable properties and the restricted views through their notification API.

### Notification and binding protocol

Assignment stores the value before value_changing. That first notification phase
propagates binding values; value_changed is the observer phase after propagation.
Both see the new value. Moving value_changing before the write makes dependent
bindings read stale data and violates glitch-avoidance tests. It is not a
cancellable pre-write notification.

Ordinary value assignment removes a provider even when the visible value does
not change. Copying a property copies only its current value. The optional
CIRCLE_PROPERTY_NONCOPYABLE switch disables property copying; this is not the
default. Propagation is synchronous recursion, so a cycle whose values stop
changing (for example two `BIND_EQ` mirrors) settles. In builds
without `NDEBUG`, a property counts the nested updates of its binding through
stack-only publication guards, which cost it no memory. After ten of them it
leaves the value alone until the outermost update returns and calls the
reactive-cpp loop handler with the location that BIND recorded. Properties are
templates, so every module has its own handler; diagnostics.hpp routes it to
`report_diagnostic()` wherever it is included. With `NDEBUG` the check is
compiled out and a diverging cycle overflows the stack. The
`REACTIVE_CPP_BINDING_LOOP_CHECK` CMake option (`AUTO`, `ON`, `OFF`) overrides
the default. An explicit value is exported with the installed package, because
applications instantiate the same templates; object layouts do not depend on it.

Font is an aggregate of reactive members with a manually forwarded aggregate
signal, not `property<font>`. Bind individual members. Do not assume property
macros accept every object with a value_changed signal.

Plain connection is an explicit-disconnect handle, not RAII. Scoped_connection
disconnects on destruction. Signal emission keeps its callback container alive;
if the signal is destroyed, remaining slots are disconnected. Disconnect/remove
callbacks before the state they capture is torn down.

### Interception and publication

Behavior requires property::intercept, not an observer that rewrites the
property after publication. One controller receives `change_request<T>`& and may
defer() the requested write. Its value reference is valid only inside the
callback; copy asynchronous goals.

Interceptor_handle<T> exposes current(), publish(), valid() and reset().
Publish bypasses interception without removing the provider. Copies share one
revocable registration; merely destroying one handle does not revoke it.
Behavior explicitly resets it. Empty callbacks are rejected.

Revocation during callbacks makes the registration inactive immediately but
defers callback destruction until nested invocations unwind, including exceptions.
Nested requests supersede pending outer requests. Stack-only publication guards
are invalidated by destruction/movement; the registration protects unwinding,
not the lifetime of the property's owner.

Property::assign reports whether publication was synchronous. Ordinary scalar
construction/writes allocate nothing internally; interception allocates when
installed. Bindings, user callbacks and allocations made by T are separate.
Preserve dependency memory tests when changing property layout or callbacks;
do not silently expand every ordinary property to optimize a rare feature.

## Object ownership and tree lifecycle

Ptr is unique ownership plus destruction notification, not shared ownership.
Move assignment empties the source before notifying the destination's
observers. During `before_destroyed()`, the destination still points to the
old object, whose tracking handles have expired. This lets the scene detach
the old object before its destructor runs. The destination receives the
replacement after notification and before destruction. Self-move has no effect.
During notification, repeated `reset()` and assignment of `nullptr` have no
effect. Moving, replacing or destroying the notifying owner calls
`std::terminate()`. See `ptr_lifetime_test.cpp` for scalar and visual-tree cases.
Tracking_ptr connects to the owner's invalidation channel. Create objects
with `make_ptr<T>()` or store them inline in `trackable<T>`.

When a derived constructor throws, the owner cannot emit `before_destroyed`
on a complete object. At the start of `item::~item()`, `invalidate_tracking()`
clears outstanding parent and anchor handles and detaches bindings before
owned children are released. Otherwise their destruction could notify an
already destroyed derived class via `children_changed`. This cannot protect
callbacks that run earlier, while the derived members themselves unwind.
`object` hides the inherited name and grants access to `item`. Subclasses
do not need to repeat the call for children owned by `item`.

For permanent visual children, follow the [custom item ownership pattern](user-guide.md#owning-children-in-a-custom-item).
When reviewing a separately owned child, test a derived constructor that
throws after attaching it. Check both `children_changed` and an independent
child destruction callback holding a tracking pointer to the parent.
Disconnecting tree callbacks alone can silence the signal while leaving
that pointer live. A guard in the throwing class's destructor cannot help
if its non-delegating constructor never completes.

Each child stores six scoped connections for its current parent. Detaching,
reparenting or destroying the parent disconnects them. Checking only the
parent pointer would let old callbacks fire again on a round trip from A
to B and back to A. These connections cannot invalidate independent observers.
`ptr_lifetime_test.cpp` covers the failure cases.

Tracking handles expire before public `before_destroyed()` callbacks run, and
all expired handles compare equal to null. Use `owner_equal()` to find the
entry of a dying object, as Container, ButtonGroup and Scene do. Expiration
alone does not notify a property that holds the handle. Container and
ButtonGroup clear their selection explicitly so that bindings on
`current_item` and `checked_button` recompute.

Item keeps non-owning visual children and separate owning storage.
The private `parent_` tracking pointer is exposed through `parent()`.
Only tree operations update the link and the child list. Public `children()`
allows traversal through a const reference. Scene roots expose owning handles
by const reference. ToolBar and GroupBox expose a const reference to a tracking
handle for their content. Constness protects the handle while retaining
mutable access to the pointed-to item.
`add<T>()` owns created items in owning_items_; add(existing reference) attaches
without taking ownership. Non-item `add<T>()` uses owning_objects_, constructing
T(item&) when possible or T() otherwise. They do not appear in children().

Reparenting invalidates both ancestor chains. For an ordinary `add<T>()` child,
the owning slot moves to the new parent. Protected `add_internal<T>(args...)`
also stores the part in `owning_items_` and marks it as internal.
The slot stays with the original component across visual parent changes,
including moves to the scene overlay. This keeps private controls and their
callbacks from outliving the component. `detach_child()` refuses ordinary
and internal children owned by their current visual parent.

For replaceable parts, `retain_item()` stores an existing owner in
`owning_items_` without attaching it. Visual attachment, detachment and
reparenting leave the owner in place. `take_retained_item()` takes the owner
out of storage without changing the visual tree. Loader uses it to discard
its old instance. StackView uses it to return a popped page and to destroy a
replaced page after its exit transition. Dialog and MenuItem retain their
default parts so they can be detached and restored.

Popup is an object, not an item. It owns its panel, backdrop and default parts,
whose visual parent is the overlay, and its creator owns the popup. `~popup()`
invalidates its handles before it releases them; `retain_part()` keeps the parts
of a derived popup until then. MenuBar keeps
its typed menu owners in attached storage. Its Container base owns the rows
in `owning_items_`, so `~item()` unlinks and destroys the rows before it
releases the attached storage. `take_menu()` can still return a `ptr<menu>`.
Children() can temporarily contain null slots until compaction.

Permanent item destruction silently removes that item's own pointer grab and hover entries;
transient unavailability or scene changes cancel the living item's input state.
Containment publication checks tracking lifetime and pointer generation after
notifications and entered/exited handlers. An accepted press is committed before
its payload handler, so removal inside that handler cannot fall through as a new
press on an underlying item; explicit rejection still propagates.

Item emits children_changed, child_geometry_changed and
child_visibility_changed without interpreting them. Layout policy does not
belong in Item. Subscribers must disconnect observations when a child leaves;
GridLayout removal is a regression-sensitive example.

Before_destroyed is emitted while the dying child may still be non-null in the
parent's list. Do not synchronously measure/re-anchor that list. Tracking_ptr
movement re-registers handlers, so vector growth can change notification order.
Queue deferred work instead of depending on arbitrary subscription ordering.
Anchors' back-reference is deliberately connected first in the Item constructor
so later destruction callbacks see the dying owner's anchors neutralized.

### Scene association and focus

Item::scene() resolves through the parent chain to scene_content_item.
Moving/detaching a subtree clears the old scene's active focus, hover, item grabs,
pointer-handler grabs and queued-work association. Do not cache a scene pointer
across reparenting.

Focus follows the Qt Quick two-level model. `focus` is a writable request that
is exclusive inside the enclosing focus scope: the nearest ancestor marked with
`set_focus_scope(true)` (FocusScope, Popup) or, failing that, the top-level item
of the tree. The scene root is therefore the single implicit scope shared by
content and overlay, and a detached tree's top item scopes its own requests.
Each scope records its request in `scoped_focus_item()`.

`active_focus` is a read-only view written only by `scene::set_active_focus()`.
It is true for the item receiving keys and every real focus scope between it
and the root. A request becomes active only when its scope already receives
input; giving a scope active focus forwards it to the deepest recorded request.
`force_active_focus()` requests focus in the item and every enclosing scope.
Clearing the active request, hiding/disabling an ancestor, or detaching or
destroying the subtree moves active focus to the nearest active enclosing focus
scope (or clears it) while preserving requested `focus` flags. Showing or enabling
an item again resumes a request its scope still records.

Inserting a subtree applies Qt's adoption rule: its top-level request (the item
itself, or the request recorded by its former top item) becomes the new scope's
request unless that scope already has one, in which case the incoming request is
cleared. If the scope receives input, the adopted item gains active focus.
Controls and editors observe `active_focus`, not `focus`, for key handling,
focus visuals and input-method sessions.

Keys go to the active item and then its ancestors. An unaccepted Tab press
(without Alt/Meta) calls `scene::move_focus()`, which uses
`next_item_in_focus_chain()`: a pre-order walk of visible, enabled items in
`children()` order, pruned at other tab fences and wrapping inside the nearest
tab fence containing the start (Popup sets `set_tab_fence(true)`) or the root.
Mnemonics are a scene key stage between application shortcuts and the focus
chain: Alt+letter/digit (without Ctrl/Meta) matches `item::mnemonic_key()` in a
pre-order walk of the tab fence containing active focus (or the root), pruned at
other fences and invisible/disabled subtrees. One match calls
`activate_mnemonic()`; several cycle focus. AbstractButton parses `&` markup
into `label_text()` plus an underline range used by the paint helpers.
Re-requesting focus on the active item updates its reason unless the reason is
`other`, so `visual_focus` follows the latest keyboard or pointer interaction.

Composite controls that should be one tab stop make themselves a focus scope
and keep an internal `focus` request (SpinBox forwards to its editor).

Attached<T>() creates one attached_object per type and item, passing item& when
supported. Attached objects are destroyed before Item's members. Layout() is
older, separately lazy metadata; do not pretend the two storage mechanisms are
identical.

## Deferred polish and layout

Set_polish_needed() schedules only the owning scene's worklist. Detached trees
keep local flags. Ensure_polished() compacts children before calling polish().
Polish_tree() walks children-first, then drains queued cross-sibling work.
A child's natural size is therefore published before its parent measures it.

Queued tracking references filter destroyed items and items moved to another
scene. An iteration cap bounds polish cycles; unattached trees repeat local
sweeps rather than using process-global work. Rendering scene A must not settle
scene B. Render and hit-testing retain ensure_polished() safety nets.

### Anchors and positioners

Anchors propagate synchronously. Sources must be the owner parent or a sibling;
two anchors on one axis derive size as well as position. Three are invalid.
As in Qt, set_*() rejects null, self, non-parent/non-sibling and third-anchor
requests and reports them through `report_diagnostic()` (category `anchors`).
A target invalidated later by reparenting is reported once until it becomes
valid again or the anchor is reset; meanwhile, as in QQuickAnchors, the
position and any stretched size that need it keep their current values. Reparenting or detaching
an item immediately refreshes its anchors and publishes both anchor axes, even
with unchanged local geometry, so dependent items revalidate their targets too.

Diagnostics are a process-wide synchronous sink (`diagnostics.hpp`), not a
logging framework: no levels, no throttling beyond what the reporter does, and
the default handler writes to stderr. Tests replace the handler to assert on
messages.

Positioners publish coordinates during deferred polish. They do not install
anchors on the axes they arrange, so skipped children retain their previous
coordinates rather than following a former neighbour. Row/Column preserve each
child's own cross-axis coordinate, shifting it only by padding changes.
Positioner transitions compare participating children's geometry before and after
reposition() and run the transition from the previous rectangle. Playbacks are
kept per child and restarted on the next move. StackView keeps exiting pages in
running_ (owning a replaced page) until their exit transition finishes.

Per-side padding initially binds to padding; assigning a side, including the same
value, replaces only that default binding. Implicit dimensions use participating
sizes, spacing and padding, independently of cross-axis offsets and stale skipped
coordinates. Grid includes the empty tracks reached by its QML traversal, using
arithmetic for trailing empty tracks to avoid allocating huge configured grids.
Right-to-left placement uses the positioner's width and updates when it changes.
Zero-sized or hidden positioner children are culled for normal rendering without
changing visible. The culling reference identifies the responsible parent, so
moving the child away or destroying that parent restores ordinary rendering.
Size-negotiating layouts intentionally do not derive from Positioner.

The repositioning_ guard covers geometry writes during reposition(). Those
writes must not recursively schedule another positioner pass. Publish derived
implicit dimensions after leaving that guard: ancestors still need to observe
the new size. Preserve the children-rectangle snapshot used during polish to
avoid destruction/reentrant-anchor hazards.

Image decoding and natural-size publication happen during polish, not first
draw. Text editors currently measure synchronously in their change handlers.
Do not document the old one-frame-late image sizing workaround as current policy.

When adding a positioner:

- Iterate current children; skip null, invisible and zero-sized entries. Ask
  `detail::explicitly_visible()`, not `visible`, which is also false below a hidden
  ancestor and would collapse the container.
- Recompute from current structure rather than assuming old list indices.
- Assign coordinates, not anchors, on the arranged axis; do not accidentally own
  child size.
- Do not reschedule inside reposition() or read its not-yet-published implicit size.
- Reuse spacing/padding conventions; Row is the smallest implementation reference.

Flow tracks when each default implicit-size binding is detached, so an
assignment or replacement binding constrains wrapping even when the dimension
keeps its current value.

### Size negotiation

Layout_attached is lazy and has one aggregate change notification, avoiding extra
storage/edges in trees that never use layouts. Metadata alone does not alter
geometry. Linear/GridLayout subscribe to hints and child geometry, then coalesce
changes through polish. They clear child anchors before owning x/y/width/height.

The solver honors minimum/preferred/maximum, margins, fill and stretch; GridLayout
also handles explicit/automatic cells, spans, RTL and uniform cells. Extra space
grows fill-enabled children. Shared nonuniform cell allocation contracts independently of
stretch below preferred sizes, using a smooth preference/minimum interpolation.
Above preferred sizes it transitions toward positive stretch ratios, applies caps,
and lets bounded children align inside cells when space exceeds their maxima.
All-zero factors use preferred-size proportions; zero factors beside positive
ones preserve preferred size until the remaining cell allocation requires more.
The private layout_allocation.hpp solver serves both linear layouts and grid
tracks. As with Qt's snapToPixelGrid, cell starts are then rounded to whole
pixels (the last cell ends at the layout size, sizes are rounded but never below
their minimum) and each child's outer position inside its cell is rounded
before RTL mirroring. Implicit sizes used as preferred hints and each cell's
minimum (with margins) are rounded up first, minus a 0.001 tolerance for
single-precision noise; explicit preferred and maximum hints are not rounded. A grid track takes the largest measured single-cell maximum, including
unbounded hints, while placement still bounds each individual item. Explicit
left/right alignment mirrors with RTL and keeps physical side margins.
Grid measurement compacts empty and equivalent coverage tracks in local cell
descriptors, preserving the public attached indices and spans. Single-cell hints
are measured before spanning requirements; each span negotiates minimum,
preferred and maximum track extents separately, with pixel rounding at that
measurement stage. Tracks without an item starting there select equal default
growth for span negotiation, matching Qt. Hiding or restoring items rebuilds
this mapping through the normal deferred layout path.
Nested layouts publish derived minimum
bounds through attached metadata, including child margins and spacing. Filling
children contribute their minimum; fixed children contribute their preferred
size. Linear and grid parents use those bounds during measurement and placement,
while explicit attached minima override them and explicit preferred or
maximum sizes cap them (Qt's `boundSize(min, pref)`). Updates coalesce through the same
child-hint notifications used for preferred sizes.
Uniform layout cells negotiate common bounds from outer hints including margins,
and a bounded average preferred hint. Placement keeps equal cell extents while
respecting each child's fill policy, maximum and alignment inside the cell.
The same rule applies along either linear axis and to grid rows/columns.
As in Qt Quick Layouts, a nested layout without an explicit maximum derives one
from its children (a filling child's maximum, otherwise its preferred size),
so a layout grows in a direction only when one of its children fills it. A non-fill child's preferred geometry
can exceed the available cell: that is the existing sizing contract, not a bug
to fix by secretly shrinking or stretching every child.

### Models and delegate lifecycle

ListView and Repeater borrow a model through `tracking_ptr<list_model<T>>`.
An inline `trackable` or heap-backed `ptr` emits `before_destroyed` before
the concrete model destructor starts. Both views use the same path as an
explicit `set_model(nullptr)`. Repeater supersedes queued changes with an
empty reset. ListView defers resets requested inside delegate updates until
iteration finishes, then retires the old entries for the next polish.

Repeater is invisible and owns generated delegates attached to its target
(the enclosing item), not under itself. Row index/data slots exist before their
visual instances. Model notifications snapshot their affected data. Direct
mutations from delegate setup and from model-driven binding notifications publish
data, indices and count before returning. Newly inserted rows may run setup
reentrantly while initial rows remain pending. Active slots prevent duplicate
construction. Range changes retain row identities and sequence numbers so an
older range cannot overwrite a later nested write, including an equal-value
write. A shared dirty-index cursor completes interrupted index passes. Updates
queued behind structural changes resolve their targets after those changes are
applied. Removing a pending row never constructs its obsolete delegate. Reset
supersedes older work.
Active slots and the delegate callable remain alive while setup runs, even if setup
replaces the model/delegate or destroys the repeater. Model subscriptions are
scoped and replaced on set_model. Repeater keeps its row collection in attached
storage on the repeater. This lets each shared row own its delegate and roles
together until the last active operation releases it. If construction fails,
the item base invalidates the repeater handle before releasing the collection.
The live visual target still receives a removal notification for each delegate.
A target is required. It uses
insert_after(nearest earlier instantiated delegate or repeater) to preserve
sibling/model order even when a later row is constructed first, without calculating
list indices or flushing the target's pending state.
Repeated linear sibling lookup can be quadratic for large insertion batches;
deferred layout coalescing does not eliminate that separate cost.

ListView uses typed models and a recycled delegate pool. `detail::row_extents` maps
rows to positions with a Fenwick tree of the measured sizes; rows not measured yet
count with an estimate. Measuring a row before the visible ones, or inserting and
removing rows there, moves `content_x`/`content_y` by the difference, together with a
flick in progress, while Qt moves the origin of the content instead. Its native
add_transition name intentionally leaves inherited item::`add<T>()` available,
including DECLARE/CHILD construction. Geometry changes retarget active
transitions from currently displayed delegate positions. Do not retain a visual
delegate as permanent model-row identity across recycling.

ListView keeps the delegate and highlight owners in the item base through
`retain_item()`. Each delegate stores its own index and data properties in
attached storage. They remain available to its destructor even when the view's
entry has already gone away. Retiring a delegate sets its index to -1. Polish
releases the retired batch through `take_retained_item()`. If the view dies
first, the item base releases the batch after invalidating the view handle.

Current-row, highlight, keyboard and positioning logic lives in non-template
item_view_base, and the delegates of a model in `detail::item_view<T, Base>`. ListView
and GridView derive from both; a grid is a list whose lines have several lanes. The
template only reports instantiated delegates
(`instance_at`) and row shifts. Because delegates are virtualized,
`current_item` is null while the current row is off-screen, unlike Qt, which
keeps the current item instantiated. The highlight is a view-owned first child
moved by one number_animation and bypasses animation without a scene or with
reduced motion.

## Runtime and scheduling

Runtime owns mutable font registrations, shortcut registrations, timer deadlines,
animation driver and balanced continuous-frame demand. Immutable system/built-in
font resources may be shared. Runtime construction does not initialize SDL.

Multiple runtimes may coexist on one thread; runtime_activation temporarily
selects the one compatibility constructors use. Explicit runtime references and
facade-owned activation keep separate embedded graphs isolated.
Objects and callbacks must not outlive their runtime. All mutation, timing, input,
rendering and GPU destruction remain owner-thread operations.

Advance accepts nanoseconds and carries sub-millisecond remainder into the
millisecond clock. Repeating timer backlog is coalesced, not replayed without
bound. Like animations, Timer treats `running` as the control: start()/stop()
assign it, its change handler schedules or cancels the deadline, and interval
or repeat changes restart a running timer. Timer callbacks run from advance(), not an SDL timer thread.
State() reports continuous_frames and the next timer deadline (zero while
background completions wait).

Background work uses a process-wide pool of at most four lazily started worker
threads (joined when the library unloads). Each runtime owns a completion
queue shared with in-flight tasks; workers push finished tasks and call the
optional `set_background_wake()` hook (application pushes an SDL user event,
which ends SDL_WaitEvent). advance() drains the queue first, then runs
completions of tasks that were not cancelled. The runtime destructor closes the
queue, so late results are dropped instead of touching a destroyed runtime.
Without pthreads (Emscripten default) the queue receives the task itself and
advance() runs the work and completion on the owner thread.

Image decoding goes through detail::decode_image_file(), a pure function that
yields an immutable raster SkImage. The runtime's image_cache keys those
images by source path with LRU eviction by pixel bytes; GPU textures stay in
Skia's per-context resource cache, created when an image is first drawn on a
device. An asynchronous Image bumps a generation counter on every source
change, so completions of superseded loads are ignored.
Wake_requested and continuous_render_changed connect this demand to a scheduler.
Request_continuous_frames() returns a move-only balanced token; legacy Application
request/release pairs store those tokens.

### Scheduler variants

| Scheduler | Wake/pacing | Presentation |
| --- | --- | --- |
| Native Application | SDL wait/poll plus runtime deadlines; continuous before_frame | SDL GPU swap or raster upload/present |
| Browser Application | RAF; clean scenes skip drawing | One canvas-backed window |
| External host | Host callbacks driven by scene/runtime signals | Host owns swaps/composition |

Native reactive mode waits for an event/deadline, drains events, advances runtime
and renders dirty windows. Continuous mode polls, advances, emits before_frame
and forces frames; presentation normally supplies pacing.
The optional vsync driver is application-specific and currently adjusts the
first registered native window; it is not an independent multi-display scheduler.

Browser polling may temporarily select setTimeout through SDL raster
initialization, so Circle restores RAF timing before advancing its clock.
Application::exec() does not return there; quit exits asynchronously without
destroying main's local objects. Do not rely on their destructors for browser
shutdown persistence.

## Scene frame algorithm

```text
property mutation → redraw → scene::request_update
  → coalesced update_requested → scheduler
  → render_if_needed(target)
  → polish → acquire → clear/preserve → draw root → submit
  → target owner presents where applicable
```

Every scene starts pending. Update_requested emits only on clean-to-pending
transition. Render_if_needed returns up_to_date if clean; render forces an
attempt. The common algorithm:

1. Reject recursive rendering with busy.
2. Drain this scene's polish work.
3. Clear pending and acquire a target frame.
4. Apply background clear/transparent/preserve options.
5. Render content then overlay and end/submit the target.
6. Emit frame_rendered for a non-snapshot submission.

Unavailable/acquisition-failed targets restore pending. Mutation during paint
re-arms a later frame. Exceptions call abort_frame(), restore pending and propagate.
Begin/end/abort must balance; never consume a requested frame on failure.

Snapshots use the same drawing path but are observational: they polish/draw
without clearing update_pending or emitting frame_rendered. Recursive snapshot
attempts throw. Fractional logical scene sizes round up for allocation before DPR.
Expose events must force render or re-arm a clean scene.

## Rendering hooks and transforms

Item::render() applies root transform and opacity and chooses ordinary content
or a layer. Override draw() for a leaf; override render_content() for custom
subtree composition. Do not duplicate render() in a control or bypass source/
opacity behavior. Flickable offsets children in render_content() and clips when `clip` is set.

Render_source() draws local content without root presentation or its own layer,
preventing self-capture. Redraw() increments content revision and propagates
visual_changed to ancestors/consumers; presentation-only changes may reuse local
content but still invalidate the parent's capture. Invalidate() clears render
state; redraw_on(properties...) connects invalidation and repaint.

The canvas transform is translation, origin shift, clockwise rotation, scale
and inverse origin shift. Children draw in already transformed local space,
never in manually accumulated absolute pixels.
Children with a negative z value draw before their parent's content; children
with a non-negative z value draw after it. Within each group, siblings draw in
stable ascending z order. Pointer targeting visits non-negative children first,
then the item, then negative children; rejected presses continue through that
order. Hover still selects a containing child/ancestor branch independently.
Scale/rotation/opacity never modify layout geometry.
Ordinary inherited opacity multiplies each item's paint; enabled layers apply
root opacity once to the completed group. Child opacity stays in the capture.

Hit-testing inverts the same matrices. To_children_space() is identity by default;
Flickable adds content offsets. Map_to_scene()/map_to_local() follow the same
parent/scroll chain and operate in logical coordinates, not framebuffer pixels.
Opacity zero does not remove hit-testing.

## Layers and effect caches

Item.layer and ShaderEffectSource each own a source_layer capture.
Its immutable gfx::texture result retains backend storage and logical bounds,
not a mutable layer or public Skia object. Captures validate source/bounds/
resolution/DPR/device identity and content revisions, polishing before sampling.
Item.layer live=false freezes content but configuration can invalidate its snapshot.
ShaderEffectSource preserves its frozen texture across bounds/resolution changes;
those take effect on explicit schedule_update or resumed live sampling. Its
completion signal covers the initial capture and explicit scheduled updates.
DPR changes or a lost device invalidate frozen backend storage.

Effect_source_proxy reuses an enabled layer or childless texture provider
when bounds/padding allow it; Image exposes its decoded snapshot. Otherwise
it owns a ShaderEffectSource. MultiEffect caches output by immutable source/mask,
geometry, DPR and parameters; uniform changes must not recapture unchanged source.
Consumers requesting different padding may reconfigure a shared source layer;
explicit sources isolate those configurations. Padded explicit sources currently
use a conservative additional proxy.

Weak references and scoped subscriptions cover source replacement/destruction.
Hide_source is reference-counted suppression of ordinary painting, not input.
Capture-stack guards make ordinary cycles transparent. Explicit recursive
sources read the last completed image, initially transparent; live feedback is
timer-paced, not a dedicated frame-synchronized feedback pass.

Effects allocate on the current frame device via gfx::make_surface(). Blur uses
Skia filters (approximately sigma = radius / 3 for compatibility radii);
MultiEffect's color/shadow/mask composition uses SkSL. There is no CPU readback
between GPU passes. Exact Qt blur pixels are not the contract.

## Backends, devices and DPR

Auto selection tries Ganesh/OpenGL and logs fallback reasons; opengl requires it
and raster selects CPU. Owned native GL requests 3.3 core (3.2 on macOS);
Emscripten uses WebGL 2. Hardware classification must not label llvmpipe,
softpipe, SwiftShader or unknown masked browser renderers as confirmed hardware.

Native presentation windows share a context/GrDirectContext backed by a hidden
resource window. Submit pending work before switching drawables. Begin_frame
makes the destination current, resets Ganesh state assumptions and wraps the FBO.
GPU presentation submits/swaps without full-frame texture upload or readback.
CPU image decoding still uploads decoded assets on demand.

Opaque textures retain their render device; native snapshots can outlive
presentation windows while the resource window exists. Browser device lifetime
is tied to the sole canvas window. Application shutdown releases/abandons devices
before SDL shutdown, so retained handles can be destroyed safely, but not read
or rendered after device shutdown.

Device identity is part of every GPU capture/effect cache key.
Context abandonment or failed make-current causes owned-device recovery on a
subsequent frame; windows join the replacement device, including frozen captures.
Failure to recreate reports an error rather than silently changing one GPU effect
to CPU. Physical driver reset/suspend remains platform-validation work.

Window logical sizes and input do not change when pixel-size/DPR events arrive.
Acquire uses physical framebuffer dimensions and applies DPR once; captures use
the same ratio unless explicitly overridden. Each offscreen allocation is limited
to 16384 per dimension and 16,777,216 pixels. Ganesh's 128 MiB cache budget is not a
global VRAM cap: retained snapshots and driver allocations can exceed it.

### Borrowed devices

External native GL/GLES targets wrap host FBOs on a borrowed device; the host owns
context, window, attachments and presentation. All intermediates use that device.
Paired save/restore callbacks preserve host state; Ganesh assumptions are reset
at the boundary. Device invalidation must precede host context destruction.
Targets remain safely unavailable after wrapper destruction/move-assignment;
no retained cache may invoke dead host callbacks.

EmbeddedView discovers the current context/FBO and shares a device per context,
while each view retains independent runtime services and queued input.
The default preserve policy restores GL state; host_resets deliberately leaves
state unspecified. Separate plugins must resolve one shared circle-core image.
See the [hosting contract](external-framework-integration.md) for state coverage,
event queue capacity, resize, invalidation and shutdown order.

`gfx::context`, which `draw()` and the frame hooks of targets get, shows only the
canvas, the opacity and the device pixel ratio. The runtime and the GPU device travel
in private members that Circle reads with `runtime_of()` and `device_of()` from
`src/private/context_access.hpp`. The SDL window, renderer and texture belong to
`gfx::window_context` in `src/private/gfx.hpp`, which Window keeps behind a pointer.

## Input routing

Scene owns focus, item grabs and independent pointer-handler grabs.
Native-free payloads cross the public host boundary; SDL translation is optional.
Scene retains the latest mouse-button mask per device even for unconsumed input.
The SDL adapter applies each button delta to this history; motion and neutral
pointer input replace it, and pointer cancellation clears it. This avoids reading
SDL's final pumped state for earlier events in the same batch.
Every device/ID press-to-release sequence is a pointer_route with its own item
grab, handler grabs and exclusive grabber; exclusive takeover is arbitrated per
route. An item or handler already grabbed by one route is not offered to
another point (a second touch on a pressed button is not delivered, as QML
MouseArea keeps its first point); a press that nothing took does not start a
route. Routes live in a std::list so references stay valid while events are
delivered. Hover uses a separate path: the top eligible item and its containing
eligible ancestors. Protected `is_hover_target()` and `on_hover(bool)` hooks let
items opt in and clear hover without canceling a pointer grab. MouseArea requires
hover_enabled for this path. An item grab restricts hover to the grabber's branch.
Previously hovered descendants keep their state without new motion delivery until
the parent's grab ends; siblings cannot acquire hover. The grabber remains tracked when hover is disabled, so release can clear its
state. MouseArea.enabled rejects new presses but preserves an accepted sequence.
`item::enabled` and `item::visible` hold the effective values. Only below an ancestor
where the property is false does an item keep a `turned_off` state with the assigned
value and an interceptor that redirects writes to it. Rendering and geometry use the
assigned visibility, `detail::explicitly_visible()`, so an invisible source can still
be captured and hidden containers keep their size. Children change before outside handlers of the
ancestor run, so code needs no walk over the ancestors.
Item visibility/enabled changes reset input and focus for the unavailable subtree;
cancellation callbacks may reset the scene's route list, so route references are
not reused across a changed pointer generation. Handler grabs are registered in
routes before their change notifications; callbacks may reset the scene without
leaving an untracked grab. Handler generation checks also revoke stale notifications
when a callback destroys or regrabs the handler. Exclusive acquisition keeps the
passive grab until release; cancellation publishes for each held grab before their
release notifications. DragHandler publishes its remembered point before centroid
notifications and checks its lifetime before continuing motion/release work;
a callback may unload the handler through Loader. Resetting the centroid is
the last member access in its cleanup path for the same reason. Axis publication
also checks the owning handler after the read-only property notification before
emitting the delta signal: a binding may already have destroyed the axis.
TapHandler fences pressed/point/time/count notifications, tap signals and
cancellation in the same way; a long-press timer checks lifetime after publishing
held time. Point reset is the last member access during cleanup. A touch release advances other active handlers at their
stationary point, preserving incremental translation accumulation.
Scene retains the latest pointer position. Visual invalidation marks hover dirty;
a frame refreshes that path after polish. A render without visual changes leaves
the existing hover state intact, matching a bare QML MouseArea after release. This updates stationary pointers after geometry,
visibility, enabled, stacking or clipping changes without synthesizing motion
payloads. SDL synthetic mouse events from
touch/pen are filtered. Focus loss or lost releases require
cancel_pointer_sequence(), which cancels every route.

detail::velocity_tracker estimates velocity from the last 100 ms of samples,
using event timestamps when hosts supply them and the steady clock otherwise.
Pointer handlers fill handler_point::velocity (scene units) and Flickable tracks
its own local-coordinate velocity, so transformed flickables flick along their
own axes. A flick is one out-quad number_animation per axis: constant
deceleration a from speed v lasts v/a and travels v²/2a, shortened to stop at
the content bounds.

Classic item hit-testing and handler collection are separate traversals.
Enabled scoped handlers are collected transform-correctly on press, including
overlapping scopes; non-visual handlers must not occlude controls/MouseAreas.
Tracking references preserve a gesture outside bounds without extending lifetime.

Passive grabs coexist with item/exclusive grabs. Exclusive takeover requires
both request permission and incumbent approval. Taking over an item also requires
can_take_over_from_items. Scene clears the item grab before canceling its pointer
state, then checks scene generation and candidate lifetime before granting the
handler its exclusive grab. A canceled callback may reset input or destroy the
candidate without leaving a stale grab. Active means exclusive, not
merely observed. TapHandler's default drag_threshold is passive; its bound-based
policies request exclusive access. DragHandler maps translations to target-parent
coordinates, honors axis constraints and permits a null target. Multi-point
gestures and device filters are not implemented.

MouseArea composed gestures honor acceptance: disconnected/rejecting handlers
do not consume a normal click; accepted double-click/hold suppresses that click.
Canceling during a press callback must not recreate a pending gesture after the
callback returns. Successful native system moves cancel that same sequence.
Wayland title-bar movement uses an SDL hit-test installed before the press,
because only SDL has the required compositor serial.

Keys route from the focused item toward ancestors; wheel stops at the first
accepting item (a mouse_area accepts it only while its wheel signal is
connected, as in QML). A handler grab also marks neutral input accepted. Input-method
preedit is separate from committed UTF-8 text. After polish, presentation frames
update the focused item's input_method_area only when changed; snapshots/captures
must not call host IME services.

Internal attached Drag follows its attachee geometry/hot spot independently of
pointer recognition. DropArea selection uses topmost eligible keys, excludes the
dragged subtree and permits rejection to try lower areas. Coordinates are local
to the receiver. Incoming SDL drops expose strings/files only at drop time;
outgoing native drags go through `platform_services::start_drag`, which SDL windows
cannot provide, so they drag internally.

## Accessibility semantics

The semantic tree is computed on demand from the item tree; nothing is cached
per item. `describe()` combines the virtual `item::describe_accessibility()`
(controls extend their base) with the disabled state and the optional
attached `accessible` overrides, looked up with `find_attached()` so querying
never creates attached objects. Bounds are axis-aligned boxes of the four
mapped corners, so rotation and scrolling are reflected.

An item can arrange the nodes of its children in `collect_accessible_children()`.
TableView uses this to put its flat delegates into `row` nodes, which have no item,
with a `cell`, `column_header` or `row_header` for each delegate in view. Row and column
counts include what is out of view. A delegate without a role gives its name to the
cell; one with a role stays inside of it. Actions that a cell's item does not handle go
up to `perform_child_accessibility_action()` of the table. `selectable` and `expandable`
without `selected` and `expanded` let adapters report the negative state.

ListView and GridView wrap their delegates into `list_item` nodes the same way and sort
them with labels, header and footer by place. ComboBox draws the rows of its popup in one
item, so each of their nodes names that item and a `part`; actions on it reach
`perform_part_accessibility_action()`. The web adapter turns a list into a `listbox`
only when it is `selectable`, because options hide the controls inside of them.

Invalidation piggybacks on visual invalidation: every `scene::request_update()`
marks semantics dirty, and attached-property changes do the same explicitly.
A presented frame flushes `tree_changed()` once after polish, before painting,
so adapters observe settled geometry. Focus notifications are synchronous from
`set_active_focus()`. Adapters must not mutate the tree from these callbacks.
Actions go through the scene, which checks scene membership, visibility and
enablement before dispatching to the item.

detail::web_accessibility (WebAssembly windows) serializes the tree to JSON,
marks the innermost focused node, which can be a cell that has no focus of its own,
skips DOM work when the serialization is unchanged (caret blinks invalidate
visually but not semantically), and rebuilds the mirror otherwise. Node ids are
pre-order indices into the last published tree, so DOM callbacks resolve items
through tracking pointers and ignore stale ids. The serialization and routing
also compile natively, which lets headless tests cover them; only the EM_JS
DOM calls are browser-specific. The browser smoke test activates a button
through its mirrored element.

## Text implementation

TextInput and TextEdit share detail::text_editor selection/editing/undo/clipboard/
preedit/caret logic; derived classes supply layout, hit-testing and painting.
TextField/TextArea use detail::text_control<editor> for background, placeholder,
theme integration and the built-in context menu. They are not Control subclasses.

Text remains UTF-8 while public positions count UTF-16 code units.
Undo records replaced byte ranges, not whole-document snapshots.
A lazy per-4-KiB index maps positions; avoid full document scans in cursor observers.
Multi-line text_layout compares changed byte ranges and relayouts affected
paragraphs; drawing skips lines outside the clip. Preserve these complexity
properties when adding editor features.

Shaping lives in detail::text_shaping (`src/private/text_shaping.*`). Native
builds link `skia::skshaper` (HarfBuzz, SkUnicode/ICU with embedded data) and
define CIRCLE_TEXT_SHAPING; WebAssembly and Skia installs without the shaping
archives use glyph advances, simple grapheme rules and break-after-space.
Button icons (detail::icon_image, `src/private/icon_image.*`) decode raster
files through the runtime image cache. SVG icons are compiled in (CIRCLE_SVG)
only when the build also shapes text and the Skia install has `skia::svg` plus
the private `src/core/SkTHash.h` its headers include, which
`scripts/build_skia.sh` installs; otherwise an SVG source is unreadable.
text_layout shapes each left-to-right paragraph once (cached per thread in a
1024-entry LRU keyed by font and text), wraps on logical code-point advances
at Unicode line break opportunities (never inside a grapheme), and cuts each
line's glyphs out of the paragraph result into an SkTextBlob plus a caret map.
Paragraphs containing right-to-left characters reshape every line with ICU
bidi so runs are reordered visually; caret x then need not grow with the
logical position. The same carets drive x_at(), byte_at(), selection spans
and drawing, and TextInput keeps two shaped strings (committed and with
preedit) for the same purpose. Fonts missing a character use the platform
font manager for per-character fallback. ICU line breaking is replaced by an
exact ASCII fast path (letters, digits, space and `. , ; : ! ? ' "`), which a
randomized test checks against ICU.

Grapheme boundaries come from the same segmentation: text_layout records a
caret-stop flag per code point and byte_at() only returns stops;
next_grapheme()/previous_grapheme() segment a bounded window (256 bytes each
way) around the caret for navigation and Delete, so pathological clusters
longer than the window degrade to window edges. TextInput caches the grapheme
starts of `text` for per-cluster password masks and display-to-source mapping.

The experimental markdown_view has three stages. `markdown_document` parses the text to
blocks and styled spans without recursion on the input beyond 32 nested containers and
without quadratic time for malformed input. `markdown_layout` shapes the spans once per
document and font, then breaks them into lines for a width, so that resizing does not
shape again. It also gives every line the bytes it shows of the document's plain text,
which selection, copying and accessibility use. The item paints only the blocks inside the clip and chooses colors while
painting, so a theme change needs no layout unless it changes the font.

Input-method state is computed with the input-method area after polish on
presented frames: `item::input_method_query()` (text_editor limits the
surrounding text to 1024 bytes around the selection and omits it for hidden
text) is compared with the previous result and pushed through
`platform_services::set_input_method_state` only when it changed. Commit replacement
ranges are applied before the committed text as one ordinary edit, so
validators and masks still apply. Windows poll `SDL_ScreenKeyboardShown()`
after starting/stopping text input and after each frame, because SDL3 has no
keyboard visibility event or rectangle.

International behavior is pinned by `test/text_conformance_test.cpp`; its
font-dependent assertions run only when the platform font manager has a
fallback font for the script, keeping CI deterministic.

Installs made before shaping support need `SKIA_INSTALL_ONLY=1
./scripts/build_skia.sh` to copy the already-built shaping archives and
`src/base/SkUTF.h` and to regenerate skiaConfig.cmake.

Every edit routed through text_editor::edit_bytes() — typing, IME commit,
paste, insert(), remove(), clear() and key deletions — first offers the
resulting text to the `accepts_edit()` hook; TextInput rejects it when its
validator reports invalid. Assigning `text`, undo and redo bypass the hook.
`finishes_editing()` gates editing_finished on focus loss. The hook receives
the edit range, so an input mask (detail::input_mask) rewrites a naive
insert/delete into overwrite/blanking of fixed code-point positions; the
editor then records the whole-text replacement as one undo step. With a mask
the editor buffer, and therefore `text`, is the full masked string. The regular
expression validator uses detail::partial_regex, a Thompson NFA over code
points, because std::regex cannot answer "is this a prefix of a match".

Context-menu touch hold uses a timer and movement threshold. Popup focus keeps
editor selection; masked text does not expose copy/cut. Clipboard paste availability
is refreshed on focus and local writes because there is no platform clipboard
change service. Hosts receive input hints, surrounding text and preedit/candidate
rectangles; explicit requests to show or hide the on-screen keyboard and the
WebAssembly surrounding-text bridge remain roadmap work.

## Animation, Behavior and transitions

Runtime's manual driver advances from advance(); optional timer_driver uses
runtime deadlines and vsync_driver uses Application before_frame. First/last
active registration changes continuous-frame demand.

Driver ticks traverse a fixed initial registration range. Removal is deferred
until the outermost tick; retain the current record so vector growth from callbacks
is safe. Epoch/generation checks postpone new/restarted registrations until the
next tick. NumberAnimation keeps execution state and its output callback alive
across external callbacks, checking owner/generation before continuing. Do not
copy every callback or allocate a vector snapshot each frame.

Initial activation may allocate registration/capacity; steady-state ticks, active
retargeting and stopped-registration reuse allocate nothing internally.
User work is outside this guarantee. Keep animation_memory_test coverage for full
ticks, completion, restarts, reuse and allocation-failure rollback.

Only a top-level animation group registers with the clock. Nested children consume
its elapsed time: sequence carries unused time, parallel advances all children.
Groups own children, reject cycles and independent child start, and prohibit
child-list mutation during playback. Instantaneous loops are bounded per tick.
Zero loops skips output. A top-level zero-loop animation keeps its writable running
control true without a driver registration or finished signal; a managed zero-loop
child completes internally so its group can advance. Natural completion alone
emits finished. Typed actions assign immediately and are not interpolation with
duration zero.

Behavior owns the supplied NumberAnimation or `property_animation<T>` without copying its configuration or
identity. It defers goals and publishes through a revocable property channel,
preserving source bindings. Retargeting uses current published state; old
generations cannot overwrite callback-driven new goals or emit stale completion.
Properties may die before base Object storage containing Behavior: destruction
must cancel without dereferencing or publishing to dead derived fields.

Native Transition is a parallel typed specification used by Popup, ListView,
StackView and positioners,
not an animation-group/state interpreter. Playback preserves source bindings,
tracks newer requested values, restores temporary opacity/scale and takes
temporary precedence over Behavior. A private controller registry coordinates
that ownership even when Behavior is detached/destroyed mid-transition.
Completion/cancellation must release publication control exactly once.
Synchronous completion must not retain stale Popup playback or duplicate closed.

## Declarative macro implementation

COMPONENT is native inheritance. BODY uses its explicit type and a static body;
base construction/body finishes before derived construction/body.
The c_get_declared_or_add free template performs child lookup by declaration tag,
avoiding duplicated inherited CRTP bases and ambiguous member lookup.
Inherited public declared children and protected tags can be reused by derived
bodies without another allocation.

Where a child goes is decided at run time by virtual functions of item:
`child_host()` names the item that keeps the children, `insert()`, `insert_after()`
and `own_child()` forward to it, and Container overrides them to keep its list of
entries. `add<T>()` passes other objects to `object_added()`, from which MenuBar and
Menu take menus. Popup mirrors these functions, because it is not an item. Code that
builds a control uses `add_internal()`, `insert_child()` and `insert_child_after()`,
which never forward. A repeater reports `creates_siblings()` and so takes no place
among the content itself.

Keep the generated scope contract (root/obj/parent/anchors/model/index) in sync
with the [user DSL reference](user-guide.md#declarative-dsl). Qualified type names
are necessary when inherited properties hide types; public aliases text_item/text
and flow_item/flow allow same-named members in standard C++.
Non-item children use item-owned object storage and have no visual anchors.

## Themes and composed controls

Scene owns a reactive theme, initialized to light_theme(); windows inherit it.
Theme values are semantic colors/metrics/motion tokens, not a global style singleton.
Theme replacement and subtree entry notify descendants and invalidate geometry/
painting. Text control member defaults follow the theme until explicitly assigned.

Most controls paint directly through Skia rather than creating hidden text/
rectangle subtrees. Compose actual objects where they add behavior: editor-derived
fields/areas, spin boxes, group boxes and overlays. Label derives from Text.

Popup intercepts `visible` requests and routes property writes and open/close
through its protected `set_visible()` hook. Internal visibility publications
use the interceptor handle so they preserve the source binding and expose
actual transition state. ToolTip overrides the hook to delay all opening paths
and cancel pending shows on close; its timer enters through the base hook after
the delay has elapsed.

Overlay is last in render order and first in hit-testing. A popup's backdrop and
frame join it as soon as the parent has a scene, and stay there while it is
closed. The frame holds the panel, whose `x`, `y`, size, opacity, scale and
visibility are the popup's own properties. `place()` computes the scene position
following QQuickPopupPositioner, publishes `x` and `y` relative to the parent and
moves the frame by the rest. While a transition runs only the frame moves, so an
animated `x` is not overwritten. The default size bindings are limited through
`width_limit_` and `height_limit_`; assigning a size replaces the binding and
with it the limit. `reposition()` runs after changes of the popup, its parent,
the scene size and, through `visual_changed`, any ancestor or scroll offset.
`item::scene_updated_` tells a popup that its parent entered or left a scene.
`detail::popup_of()` finds the popup of an item inside a panel.
Dim and dismissal are independent; release-outside policies require modal input
capture. Nested/concurrent overlay focus and replacement ownership need explicit
contracts, not assumptions that tracking_ptr owns arbitrary subcontrols.

Menu owns the rows it generates for submenus and observes the submenu objects.
As in Qt, a submenu's parent is its row. The parent menu relationship determines submenu placement, focus navigation and hierarchy
dismissal. Outside-parent dismissal for a cascading menu treats visible ancestor
menus as inside.

Drawer overrides `place()` and limits the backdrop to the strip along
its edge. The default slide publishes samples to `position` without replacing
its binding. A public pointer handler on the overlay watches edge presses
passively. It starts the slide only after winning the exclusive grab, then
settles to an endpoint on release or returns to the starting state on cancel.

Replaceable parts follow one explicit ownership rule: a part the control creates
is owned by it, a part supplied as an existing item is observed and its caller
keeps the owner. Default Dialog parts are owned by Dialog; custom
header/footer/content parts are observed. Container applies the same rule per
entry: `add_item<T>()` creates an owned entry, `add_item(item_ptr)` and
`insert_item()` observe, `remove_item()` destroys only owned entries and
`take_item()` returns an owned entry's ptr (null for observed ones). Each entry
also watches its item's destruction so an externally destroyed item leaves the
list. Container content items are direct visual children; subclasses lay them
out from `content_changed()` and may add non-content children (TabBar's
indicator). StackView instead owns a LIFO page lifecycle and is not a Container.

Style motion changes only visual state: logical checked/current_index changes
immediately. Switch, CheckBox, RadioButton, TabBar indicator and indeterminate
ProgressBar animate; pointer-driven Slider/ScrollBar values remain immediate.
Reduced-motion or non-positive theme durations settle without background timers.
Attached ToolTip shares a popup per scene; owner redraw/geometry updates must not
restart delay/timeout. Indicator attachments bind to Flickable and manage runtime
activity timers.

## Contributor workflow and source map

Before adding public members, use the [QML compatibility rules](qml-guide.md#api-compatibility-rules)
and consult [unresolved foundations](roadmap.md#foundations-and-unresolved-decisions).
Names, types, defaults, mutability and user/programmatic signal semantics are part
of the contract. Do not paper over known missing foundations with incompatible API.

| Files | Responsibility |
| --- | --- |
| include/circle/reactive, reactive-cpp dependency | properties, pointers, signals and bindings |
| include/circle/item.hpp, src/item.cpp | ownership, transforms, invalidation, polish |
| include/circle/runtime.hpp, src/runtime.cpp | isolated services, clock, demand |
| include/circle/scene.hpp, src/scene.cpp | scene frame algorithm and input |
| src/application.cpp, src/window.cpp | SDL/browser scheduling and presentation |
| include/circle/render_target.hpp, src/opengl.cpp | frame targets and borrowed devices |
| src/private/gfx.*, source_layer.*, effect_source_proxy.* | backend surfaces, capture and caching |
| src/text_editor.cpp, src/private/text_layout.*, src/controls/private/text_control.* | editor core, layout and themed composition |
| src/experimental/markdown_view.cpp, src/private/markdown_document.*, markdown_layout.* | experimental Markdown item, parser and layout |
| include/circle/declarative.hpp | DSL expansion and declared-child lookup |
| test | headless behavioral/pixel tests, memory tests and opt-in GPU integration |

Build/test commands and code style are in [AGENTS.md](../AGENTS.md).
Headless tests use raster + dummy SDL. GPU integration is opt-in
(`-DCIRCLE_GPU_TEST=ON`); `CIRCLE_REQUIRE_HARDWARE=1` rejects software GL.
Browser smoke tests exercise the Emscripten build when Chromium/emrun are available.
Unit/pixel tests do not establish live Wayland, macOS, Windows or context-loss
coverage: report which platform paths were actually exercised.

### Continuous integration

[Build and test](../.github/workflows/build.yml) runs on pushes, pull requests
and manual dispatch. Native Ubuntu jobs use `ci-gcc`, `ci-clang`, `ci-asan` and
`ci-ubsan` presets. Each runs the raster suite; `ci-clang` and `ci-asan` also run the
GPU and dynamic-plugin tests under Xvfb with Mesa software GL, without leak detection
because Mesa leaks on its own. This verifies GL
integration, not hardware acceleration. Sanitizer presets instrument Circle and C++ test dependencies; SDL C sources
and the cached release Skia archive are not instrumented.
Skia-facing implementation and backend-test translation units disable the UBSan
`vptr` check because release Skia lacks RTTI; otherwise instrumented inline calls
would introduce undefined Skia typeinfo symbols. The public-only consumer retains
`vptr` checking. Other UBSan checks remain active. ASan enables leak detection;
UBSan stops on its first diagnostic. Repository
branch rules must require these checks to make failures block merges.

For local reproduction, configure the chosen preset, build `build/<preset>`,
then run `ctest --test-dir build/<preset> -LE gpu --output-on-failure`.
Configure with `-DCIRCLE_GPU_TEST=ON` to register display tests and run them
using `xvfb-run -a ctest --test-dir build/<preset> -L gpu --output-on-failure`.
GPU tests require Mesa/GL/EGL and X11 development/runtime packages.

The browser job builds the pinned Skia Emscripten toolchain, configures
`wasm-debug`, and runs both WebGL/SwiftShader and raster smoke tests in Chromium.
An empty browser test set fails CI. Ubuntu 24.04 restricts unprivileged user
namespaces through AppArmor, so the job lifts that restriction before the tests
instead of disabling Chromium's sandbox. Skia caches are invalidated by changes
to its build scripts or patches. Failed jobs retain CTest logs as artifacts.

[Platform builds](../.github/workflows/platform-builds.yml) runs on pushes and
pull requests that touch build inputs. It builds Release Skia and Circle with
examples on Windows (MSVC) and macOS runners and runs the raster suite there,
and cross-builds the Android/arm64 library. Each Skia install is cached as soon
as it is built, so a failing Circle build does not discard it. GPU integration
on Windows and macOS and physical-driver recovery still require separate
validation.

### Third-party licenses

`install_licenses()` in `scripts/skia/common.sh` asks GN which third-party
directories the platform's Skia archives contain and copies their licenses into the
Skia package. A dependency without a known license fails the Skia install.
`cmake/ThirdPartyNotices.cmake` joins them with those of SDL, reactive-cpp and the
built-in fonts into `THIRD-PARTY-NOTICES.txt`. When you compile another library or
font into Circle, add its license there and to the `circle-third-party-notices` test.
A Skia installed before this needs `SKIA_INSTALL_ONLY=1 ./scripts/build_skia.sh`;
Circle's configuration warns about it.

### Lifetime stress coverage

`test/lifetime_stress_test.cpp` exercises 64 generations of owned subtree
transfers, 2,048 child destructions and tracking-reference invalidation with
queued polish. It also replaces runtime graphs 128 times with pending repeating
timers and animations, checking cancellation, continuous-frame accounting and
restoration of the surviving runtime. Run just these cases with
`CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy build/<preset>/test/circle-test "[lifetime]"`.
They run in the ordinary raster suite, including sanitizer CI.

The GPU `circle-multi-plugin` test additionally reloads one module 16 times
while another view survives, checks independent clocks and queued-input teardown,
and recreates the native GL context four times. These are synthetic lifecycle
checks; they do not simulate physical driver resets or OS suspend/resume.

`circle-shared-scene` runs without a GPU on every desktop platform. A program loads the
same plugin built with and without assertions, shows its items in one scene and reloads
both after the scene is gone. They have to stay loaded until then: templates of
reactive-cpp are compiled into each module, and a signal creates its list of connections,
with the vtable of the module that runs the code, on first use.

### Shared-library exports

Native `circle-core` uses explicit `CIRCLE_API` declarations from
`circle/export.hpp`: DLL export/import on Windows, default visibility on ELF
and Mach-O, and an empty annotation for the static Emscripten build.
`CIRCLE_BUILDING_LIBRARY` is private to compilation of the library;
`CIRCLE_STATIC` is reserved for internal static consumers. Public compiled
classes, exported base classes, the two compiled TextControl specializations
and free functions carry the annotation. Header-only generic templates do not.

`circle-core-objects` compiles the implementation once with hidden visibility.
The shared library and the non-installed `circle-test-core` archive reuse those
objects. Internal raster/GPU unit tests link the archive so private renderer
functions need not become shared ABI. Dynamic plugins and the separate
`circle-public-api-test` still link `circle::core`; the latter deliberately has
no backend-header or backend-library dependency.

On Linux, `cmake/public-symbols.txt` is the reviewed allowlist of public type
and free-function owner families. `cmake/Exports.cmake` generates an ELF version
script from it, exporting class members and exact public RTTI/vtable names while
hiding STL instantiations, private nested RTTI, Skia, SDL and current-context
implementation symbols. A post-link `scripts/audit_symbols.py` check rejects
symbols outside the allowlist. Add an owner deliberately when introducing a new
compiled public type or free function; do not widen the list to a namespace.
The owner list controls exported surface, not compatibility of individual
signatures or object layouts across releases or toolchains.

Reproduce the ELF audit with
`python3 scripts/audit_symbols.py build/ci-gcc/src/libcircle-core.so`.
Windows and macOS CI build and link the shared library, its public consumer and
plugins with the source annotations, but there is no platform-native export
audit; the ELF audit does not validate PE/Mach-O.

### Performance baselines

The opt-in native `CIRCLE_BENCHMARKS` target, enabled by the `perf` preset,
uses the same implementation objects through `circle-test-core` without Catch2.
It can be built with `CIRCLE_TEST=OFF`. The cases measure scene hit-test
traversal, layout/polish, full text layout, large-document edits, PNG decoding
and raster layer/effect rendering. The harness emits JSON lines with batched
median/p95 timings, compiler and configuration. `scripts/run_benchmarks.py`
validates the case inventory, records the host and compares p95 against
`benchmarks/budgets.json`; `--check` optionally makes overruns fatal on Release.

See [workloads, initial measurements and budget policy](../benchmarks/README.md).
CI retains a separate Release performance artifact without gating variable
hosted runners on absolute times. Sanitizer and Debug timings are not the
reference envelope. GPU, cold I/O, memory and international-text performance
remain separate measurements rather than implicit claims of this harness.

### Font cache shutdown and sanitizer coverage

Shared immutable font resources count live `font_database_impl` instances rather
than movable database handles. Destroying an implementation releases its local
typefaces and custom manager; the last one purges Skia's strike/typeface caches.
Closing another runtime leaves caches available to surviving font databases.
The shared repository initializes cache statics before its own construction
finishes so their shutdown order remains valid. Database move operations live
out of line because the public header only forward-declares the implementation.
A Skia-only reproduction confirmed that rendering without font-cache purge
retained Fontconfig patterns; purging after the last font service removes that
retention without disabling LeakSanitizer.

The allocation-counting test overrides nothrow new/delete alongside ordinary
new/delete. This keeps Catch2's nothrow allocations in the same malloc/free family
as the counter and preserves ASan allocation/deallocation mismatch checking.

Catch2 2.x flattens list-valued discovery properties. `test/headless.cmake` applies
all environment entries after the generated test list is included, ensuring each
raster case actually receives both the SDL3 `SDL_VIDEO_DRIVER=dummy` setting and
the legacy `SDL_VIDEODRIVER=dummy` fallback. GPU tests clear both instead. Inspect
`ctest --show-only=json-v1` when changing this configuration; a raster renderer
alone does not guarantee that SDL avoids X11/Wayland and native driver services.
