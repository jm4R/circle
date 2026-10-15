# Circle — Architecture

## 1. Reactive System (`reactive-cpp`)

Circle is built on an external dependency `reactive-cpp` which provides the
reactive primitives used throughout the entire codebase.

### `property<T>`

An observable value container. Notifies observers when the value changes.

```cpp
property<int> x{42};
x.value_changed().connect([](auto& p) { std::cout << *p; });
x = 100; // fires value_changed
```

Key properties:
- `operator*()` / `operator const T&()` — read value
- `operator=(value)` — write value, fires `value_changing` then `value_changed` (only if value actually changed). Both signals see the new value: the first propagates binding values, the second notifies observers after propagation. Moving the first signal before the write breaks this glitch-avoidance protocol.
- `assign(value_provider_ptr<T>)` — bind to a computed expression
- `detach()` — break binding, revert to plain value
- Signals: `value_changed`, `value_changing`, `before_destroyed`, `moved`

Properties are **non-copyable by default** when `CIRCLE_PROPERTY_NONCOPYABLE`
is defined. Currently they are copyable (copies the current value, not the
binding).

### `ptr<T>` and `tracking_ptr<T>`

A two-pointer ownership model analogous to `shared_ptr`/`weak_ptr`, but with
**signal-based invalidation** instead of reference counting.

| Type | Owns | Nullifies on destroy | Use case |
|------|------|----------------------|----------|
| `ptr<T>` | yes | — | owning handle (parent holds children) |
| `tracking_ptr<T>` | no | yes (auto-nullifies) | safe non-owning reference |

```cpp
ptr<item> owned = make_ptr<item>();       // owns
tracking_ptr<item> ref = owned;           // tracks, does not own
owned = nullptr;                          // fires before_destroyed
assert(!ref);                             // ref is now null
```

`ptr<T>` fires `before_destroyed` on `reset()`. `tracking_ptr<T>` connects to
that signal and nullifies its raw pointer.

`enable_tracking_from_this<T>` — base class that enables obtaining a
`tracking_ptr` to `this` without a `ptr<T>` on hand:

```cpp
class item : public enable_tracking_from_this<item> { ... };
tracking_ptr<item> ref = item.tracking_from_this();
```

### `signal<Args...>`

Observer pattern. `connect()` returns a `connection` (RAII handle that
auto-disconnects on destruction). `+=` connects without returning a handle
(fire-and-forget).

### `BIND(...)` macro

Creates a `value_provider` that recomputes when any of the listed properties
change:

```cpp
r->radius = BIND((r->height, h), h / 3);
// radius stays = height/3 reactively
```

---

## 2. Object Model

### `object`

Base class for all framework objects. Extends `enable_tracking_from_this<object>`.
Non-copyable, non-movable.

```
object
├── item              — visual tree node
│   ├── rectangle
│   ├── shape
│   ├── rectangular_glow
│   ├── rectangular_shadow
│   ├── shader_effect_source
│   ├── shader_effect
│   ├── multi_effect
│   ├── glow
│   ├── inner_shadow
│   ├── drop_shadow
│   ├── opacity_mask
│   ├── radial_gradient
│   ├── conical_gradient
│   ├── text_item (public alias: text)
│   ├── text_input
│   ├── text_edit
│   ├── image
│   ├── border_image
│   ├── mouse_area
│   ├── flickable
│   │   └── list_view_base
│   │       └── list_view<T>
│   ├── scroll_area
│   ├── repeater<T>
│   ├── loader
│   ├── linear_layout
│   │   ├── row_layout
│   │   └── column_layout
│   ├── grid_layout
│   ├── scene_content_item (alias: window_content_item)
│   └── positioner    — arranges children (see §4)
│       ├── row
│       ├── column
│       ├── grid
│       └── flow
├── timer
├── animation
│   ├── number_animation
│   ├── animation_group
│   │   ├── sequential_animation
│   │   └── parallel_animation
│   └── property_action<T>
├── transition
└── component          — optional native owned-item factory
```

### `item`

Core visual item. Every element in the UI tree is an `item`.

**Properties:** `x`, `y`, `width`, `height`, `implicit_width`,
`implicit_height`, `scale{1.0f}`, `rotation{0.0f}`, `opacity{1.0f}`,
`transform_origin{center}`,
`visible{true}`, `enabled{true}`, `focus`, `parent` (tracking_ptr), and the
QML-shaped attached metadata accessor `layout()`

`width` / `height` fall back to `implicit_width` / `implicit_height` when not
explicitly assigned, mirroring QML. Items that know their natural size
(`text`, `text_input`, `text_edit`, `image`, positioners) set the implicit
size; assigning `width` / `height` explicitly breaks the fallback.

**Signals:** `key_pressed(key_event&)`, `key_released(key_event&)`,
`visual_changed()` (subtree presentation/content changes, used by effect sources).

**Tree management:**
- `add(item_ptr child)` — adds a child, sets `child->parent`
- `add<T>()` — creates, adds, and returns a `tracking_ptr<T>` to the new child.
  For a non-item `object` (pointer handler, `timer`, ...) it constructs
  `T(*this)` when possible and `T()` otherwise, keeps it in `owning_objects_`
  and does not add it to `children()`
- `insert(child, index)` — inserts at a position in the child list
- `insert_after(sibling, child)` — inserts directly behind `sibling`, or
  appends if `sibling` is not a child. Preferred over `insert()` when the
  caller knows a neighbour but not an index — it does not depend on the
  internal indexing and tolerates not-yet-compacted null slots
- `children()` — returns list of children (non-owning `tracking_ptr`)
- `detach_child(child)` — protected operation for subclasses that separately
  own a child; removes it from the visual tree without destroying the external
  `ptr`. It rejects children owned by the base `add<T>()` storage.
- Ownership is held in `owning_items_` (vector of `ptr<item>`)

**Child notifications.** `item` reports what happened to its children and
deliberately does not interpret it. Subclasses subscribe to what they need:

| Signal | Fired when |
|--------|-----------|
| `children_changed` | a child was added, inserted or destroyed |
| `child_geometry_changed` | a child's `x`, `y`, `width` or `height` changed |
| `child_visibility_changed` | a child’s `visible` changed |

This is what keeps positioning out of `item`: the base class has no
`reposition()` and no idea that `visible` matters to anyone. See
`positioner`.

**Deferred work (`polish`).** A generic once-per-frame hook, equivalent to
Qt's `polish()` / `updatePolish()`:

- `set_polish_needed()` — request `polish()` to run before the next render;
  attached items enter their scene's worklist, while unattached items retain
  their local pending flag
- `polish()` — protected virtual hook, runs at most once per request
- `ensure_polished()` — flush now; also compacts the child list, so `polish()`
  always sees a list without null slots
- `polish_tree()` — flush a whole subtree **children-first**, then drain the
  worklist

`scene::render()` calls `polish_tree()` on its private root before acquiring a
target. `polish_tree()` first walks the subtree bottom-up (`polish_subtree()`):
a child publishes its size before the parent that derives its own size from it
runs. That deterministic order handles positioners and their descendants in a
single pass.

The scene-local worklist covers what tree order *can't* express: an item's
`polish()` rescheduling something other than an ancestor still being walked (a
sibling reacting to a sibling, for instance). `set_polish_needed()` queues an
attached item in its owning scene; `polish_tree()` then calls
`ensure_polished()` on queued tracking references until empty or a hardcoded
iteration cap gives up, the same fallback Qt's polish loop detector uses.
Items moved to another scene and destroyed items are filtered safely. An
unattached tree has no shared queue, so `polish_tree()` repeats its own subtree
sweep while local pending work remains.

`render()` and `find_mouse_target()` still call `ensure_polished()` as a safety
net for items reached outside a `polish_tree()` pass. Call either explicitly
only when reading geometry that must be current *right now* — as tests do.

Deferral is what makes reacting to destruction safe: `before_destroyed` fires
while the dying child is still present and non-null in `children_`, so acting
immediately would mean anchoring to an object about to disappear. Handler
ordering cannot be relied upon either, because `tracking_ptr`'s move
constructor re-registers its nullify handler and any `children_` reallocation
re-registers all of them.

**Rendering:**
- `render(ctx)` — applies transform and opacity, then selects local content or
  cached layer composition
- `render_content(ctx)` — draws the item and clipped children; custom subtree
  components override this hook instead of duplicating `render()`
- `render_source(ctx)` — captures local content without root presentation or
  the root's own layer
- `draw(ctx)` — virtual, overridden by visual subclasses (no-op in base `item`)
- `texture(ctx)` / `is_texture_provider()` — expose an enabled layer, decoded
  image, or explicit source snapshot
- `invalidate()` — virtual, clears cached render state
- `redraw()` — increments the content revision, emits `visual_changed`, and
  propagates to ancestors and the window; presentation-only changes preserve
  the local capture but invalidate the parent's content
- `redraw_on(props...)` — convenience: connects `value_changed` → `invalidate + redraw`

**Transform (`scale` / `rotation` / `transform_origin`):**

Position, scale, and rotation are nested `SkCanvas` transforms, not absolute
coordinates: `item::render()` wraps `draw()` and the children loop in
`canvas->save()` / `apply_transform(ctx)` / `canvas->restore()`, so a child
never computes its own screen position — it only ever draws in its parent's
already-transformed local space.

```cpp
SkMatrix item::transform_matrix() const
{
    SkMatrix matrix;
    matrix.preTranslate(x, y);
    const auto [ox, oy] = origin_offset();   // derived from transform_origin
    matrix.preTranslate(ox, oy);
    matrix.preRotate(rotation);              // degrees, clockwise
    matrix.preScale(scale, scale);
    matrix.preTranslate(-ox, -oy);
    return matrix;
}

void item::apply_transform(gfx::context& ctx) const
{
    ctx.canvas->concat(transform_matrix());
}
```

`transform_origin_t` mirrors QML's `Item.TransformOrigin`: `top_left`, `top`,
`top_right`, `left`, `center` (default), `right`, `bottom_left`, `bottom`,
`bottom_right`. `scale`, `rotation`, and `transform_origin` are purely
visual — they never feed back into `width`/`height`/`x`/`y`, so
`anchors` and `positioner` are completely unaffected by a transformed item
(a scaled or rotated child never pushes its anchored siblings).

**Rectangular shadows:**

`rectangular_shadow` mirrors Qt 6 `QtQuick.Effects.RectangularShadow`: it is a separate visual item, not a group of `rectangle` properties. It draws only a rounded-rectangle shadow using `color`, `blur`, `spread`, `radius`, and `offset_x`/`offset_y`. Typical usage is to place it as a sibling below the visual rectangle and bind its geometry and radius to that rectangle:

```cpp
auto shadow = root->add<rectangular_shadow>();
shadow->anchors.fill(panel);
shadow->radius = BIND_EQ(panel->radius);
shadow->blur = 24;
shadow->spread = 4;
shadow->offset_y = 8;
```

Like QML `RectangularShadow`, this is a fast path for rectangular or rounded-rectangular shadows. It does not render a source item or participate in hit-testing; shadow overflow does not change the item's layout bounds. Shadows for `text`, `image`, and whole subtrees are implemented by `multi_effect` using source alpha. The `rectangular_shadow.cached` property remains a compatibility placeholder; that component still draws directly.

`rectangular_glow` is the corresponding source-free Qt5Compat `RectangularGlow` fast path. `glow` captures arbitrary source alpha and composites its blurred, colorized copy behind the source. Both render through Skia and preserve overflow outside layout bounds.

**Layers and source effects:**

`item.layer` and `shader_effect_source` share the internal `source_layer`
capture implementation. `multi_effect` reuses existing texture providers or
creates a capture proxy, then combines blur, arbitrary-alpha shadows, color
adjustments, and masks. `inner_shadow` uses the same texture-provider and
source-capture path, but composites a blurred inverse-alpha mask inside an
arbitrary source shape. `item.layer.effect` attaches a `multi_effect` to the
layer's implicit source. See [Layers and MultiEffect](effects.md) for API,
cache/lifetime contracts, Qt references, examples, and backend limitations.

**Opacity:**

`opacity` is a visual property in the `0.0f..1.0f` range. Rendering carries
an effective opacity in `gfx::context`, multiplying each item's local opacity
with its parent's effective opacity before drawing the item and recursing into
children. Component `draw()` methods multiply their own paint alpha by that
effective value, so local color alpha composes naturally with `Item.opacity`.

This mirrors QML's non-layered opacity behavior: inherited opacity is applied
to each item individually, not by rendering the whole subtree into one opacity
layer. That distinction matters when sibling children overlap. Like `scale`
and `rotation`, `opacity` never feeds back into `width`/`height`/`x`/`y`,
`anchors`, or `positioner`, and `opacity == 0` does not disable hit-testing.

`layer.enabled` changes opacity to group composition: the local subtree is
captured at full root opacity, then the completed texture receives the root's
inherited opacity once. Child opacity is retained inside the capture.

`flickable` overrides `render_content()` to clip and offset children by
`content_x`/`content_y`; root presentation and layer capture use the common
`item` path. See `to_children_space()` below for the hit-testing counterpart.

**Hit-testing:**

`contains_point()` / `find_mouse_target()` invert the same per-item transform
instead of walking accumulated absolute coordinates:

- `to_local(parent_x, parent_y)` — private; inverse of `apply_transform()` for
  *this* item alone, mapping a point from the parent's local space into this
  item's own `(0,0)..(width,height)` box.
- `to_children_space(local_x, local_y)` — `protected virtual`; identity by
  default, maps this item's local box space into the space its children's
  `x`/`y` are defined in. `flickable` overrides this to add
  `content_x`/`content_y`, so hit-testing follows scroll offset exactly like
  rendering does.
- `map_to_local(device_x, device_y)` — public; walks up the `parent` chain,
  composing `to_local`/`to_children_space` at every level, so any item can
  convert a raw device/window-space point (e.g. from an `SDL_Event`) into its
  own local coordinates. Used by `text_input` (click → cursor index) and
  `scroll_bar` (drag thumb) instead of manual pixel arithmetic.
- `find_mouse_target()` recurses top-down using the same two primitives, so a
  single tree walk correctly accounts for every ancestor's scale, rotation, origin, and
  (for `flickable`) scroll offset.

**Pointer handlers:**

`pointer_handler` is a non-visual `object` attached to an immutable scope
`item` passed to its constructor. This constructor is the native C++ equivalent
of declaring a QML pointer handler inside an Item: read-only `parent` identifies
the event scope, while writable `target` initially points at the same item and
may later be reassigned independently.

Pointer handlers do not participate in `find_mouse_target()`. On a press,
`window` performs a separate transform-correct traversal and collects every
enabled handler whose parent bounds (plus `margin`) contain the point. This
keeps handlers on overlapping items observable and prevents a non-visual
handler from blocking an existing `mouse_area` or control. Accepted handlers
are retained as non-owning `tracking_ptr`s for the gesture, so motion and
release continue outside the original bounds without extending handler
lifetime.

Passive grabs coexist with the classic item grab and with an exclusive handler.
An exclusive handler can replace another exclusive handler only when its
`grab_permissions` and the current handler's approval flags both allow it.
`active` is read-only and true only for the exclusive grab; `grab_changed` and
`canceled` expose transitions. Only SDL mouse events and one in-flight pointer
sequence are normalized today; touch/multi-point routing, device and pointer
type filters, cursor-shape overrides, and takeover from classic item grabs
remain future extensions.

`tap_handler` implements the QML gesture-policy names and defaults to
`drag_threshold`, therefore taking only a passive grab. Its read-only
`point`, `pressed`, `tap_count`, and `time_held` properties are updated
through the reactive property API. `within_bounds`,
`release_within_bounds`, and `drag_within_bounds` request an exclusive grab.
Mouse button masks and modifier requirements are configurable; tap,
single-tap, double-tap, cancellation, and timer-backed long-press signals are
available. The current implementation uses a fixed 400 ms multi-tap interval
and updates `time_held` on pointer delivery and the long-press timeout rather
than once per rendered frame. Device/pointer-type filtering and Qt 6.5
`exclusive_signals` remain missing.

`drag_handler` begins with a passive grab and requests an exclusive grab after
the enabled-axis distance exceeds `drag_threshold`. Its writable `target`
defaults to the handler parent, may reference another item or be null, and is
translated in the target parent coordinate system so ancestor transforms and
flickable offsets do not distort pointer deltas. Read-only `centroid` and
`active_translation`, writable `persistent_translation`, per-axis enable/range
constraints and delta signals, and the four QML snap modes form the supported
API subset. A null target leaves geometry unchanged while still accumulating
translations. Persistent translation intentionally remains writable and moves
the current target by the assigned delta.

The handler currently recognizes one mouse point. Multi-point centroid and
velocity calculation, accepted device/pointer-type filters and axis momentum
are not implemented.

### Drag and drop

The QML data-transfer API is split as in QML. `item.attached<drag>()` is the
attached `Drag`: writable `active`, `source` (the attachee by default),
`hot_spot`, `keys`, `mime_data` (format to string), `supported_actions` and
`proposed_action`, read-only `target`, and `start()`, `start(actions)`,
`cancel()` and `drop()`. `drop_area` is `DropArea`: `keys`, read-only
`contains_drag`, the read-only `drag.x`, `drag.y` and `drag.source` group, and
the `entered`, `position_changed`, `exited` and `dropped` signals carrying a
`drag_event` (`DragEvent`). `drop_action` holds the `Qt.DropAction` values.

These are internal drags in the QML sense. While `active`, the drag follows
the attachee's `x`, `y` and `hot_spot` and delivers events at the hot spot in
scene coordinates, so binding `active` to a `drag_handler` that moves the item
is enough. The topmost enabled `drop_area` under the hot spot whose `keys`
share an entry with the drag's `keys` (any drag when empty) receives
`entered`; it becomes the `target` unless its handler sets
`drag_event::accepted` to false, in which case lower areas are tried. Areas
inside the dragged item itself are skipped. Leaving the target sends `exited`
before the next area is entered. `drop()` delivers `dropped` to the target
only, which must accept the event, and returns the accepted action or
`drop_action::ignore`; setting `active` to false or `cancel()` sends `exited`
instead. `drag_event` coordinates are local to the receiving area, and its
`text()`, `html()` and `urls()` read the `text/plain`, `text/html` and
`text/uri-list` entries of the MIME data.

A `window` also delivers drags from other applications, reported by SDL as
drop events. Their content is only known when they are dropped, so while
hovering they reach only drop areas without `keys`. On drop the event carries
files as `file://` URLs in `text/uri-list` and text as `text/plain`, its
`keys` are those formats, as in Qt for external drags, the source is null and
the proposed action is copy. A drag that leaves the window without dropping
sends `exited`. In the browser SDL ends each hover right away and copies
dropped files into the in-memory file system, so drop areas highlight only
briefly and receive `file:///tmp/filedrop/...` URLs.

`Drag.dragType`, `Drag.Automatic` platform drags, `dragStarted` and
`dragFinished`, image sources and non-string MIME data are not implemented.

---

## 3. Visual Components

### `rectangle`

Filled rectangle with optional rounded corners, solid color or gradient, and
border.

| Property | Type | Description |
|----------|------|-------------|
| `color` | `color` | fill color |
| `radius` | `unit` | shorthand — sets all four corner radii |
| `radius_top_left` | `unit` | top-left corner radius |
| `radius_top_right` | `unit` | top-right corner radius |
| `radius_bottom_right` | `unit` | bottom-right corner radius |
| `radius_bottom_left` | `unit` | bottom-left corner radius |
| `antialiasing` | `bool` | default true |
| `gradient` | `gradient` | overrides solid color if set |
| `border_color` | `color` | stroke color |
| `border_width` | `unit` | stroke width (inset — drawn inside bounds) |

Setting `radius` propagates to all four individual properties via
`value_changed`. Individual properties can be set independently afterwards.
Radii that would cause adjacent corners to overlap are scaled down
proportionally (W3C algorithm, same as CSS `border-radius`). Border is drawn
inset; inner corner radius is `max(0, r − border_width)`.
### `shape` / `shape_path`

`shape` is a visual item for drawing ordered, filled and stroked paths. Its
`paths` property contains value-type `shape_path` models, analogous to the
way `rectangle::gradient` contains a value-type `gradient`. Assigning a new
list rebuilds the cached Skia paths synchronously, updates `bounding_rect()`
and publishes the path's right/bottom edges as `implicit_width` /
`implicit_height`.

A `shape_path` contains an ordered `std::variant` list of `path_line` and
`path_angle_arc` values. These are model data, not `object` or `item`
children, so the visual child tree and the declarative `CHILD` macro are
unchanged. Build the model before assigning it:

```cpp
shape_path outline{20, 20};
outline.fill_color = argb(0x00000000);
outline.stroke_color = red;
outline.stroke_width = 4;
outline.add(path_line{180, 20})
       .add(path_angle_arc{180, 50, 30, 30, -90, 180, false});

auto drawing = root->add<shape>();
drawing->paths = std::vector{outline};
```

`path_line::relative_x` and `relative_y` are optional. An engaged relative
coordinate takes precedence over the absolute coordinate for that axis,
including when its value is zero. `path_angle_arc` uses clockwise degrees
with zero at 3 o'clock; `move_to_start` starts a new contour when true and
connects from the previous point when false. Sweeps of 360 degrees and more
are split internally so full ellipses remain well-defined in Skia.

`shape_path` supports solid colors, horizontal/vertical linear
`fill_gradient`, odd-even/non-zero fill rules, stroke width, cap/join/miter
styles, and solid or dashed strokes. A gradient spans the tight bounds of its
path and takes precedence over `fill_color`. Dash entries and offsets use units
of stroke width, matching Qt Quick Shapes. Transparent fill or stroke colors
disable the respective solid-color pass; a negative stroke width disables
stroking.

The model deliberately has value semantics. To animate it, bind the whole
`paths` property to ordinary reactive inputs and return a newly built list.
Individual path elements do not have identity and cannot be direct
`number_animation` targets. Item/texture fills, path trimming, shape-aware
containment, resize/alignment modes, and asynchronous or selectable renderers
are not implemented.


### `text`

Text label. The implementation class `text_item` is exposed as `text`.
`\n` in the `text` property starts a new line regardless of `wrap_mode`.

| Property | Type | Description |
|----------|------|-------------|
| `text` | `string` | text content (`value` is a compatibility reference) |
| `color` | `color` | text color |
| `font` | `font` | font settings |
| `wrap_mode` | `wrap_mode_t` | `no_wrap` (default), `word_wrap`, `wrap_anywhere` or `wrap` |
| `horizontal_alignment` | enum | `align_left`, `align_right`, `align_hcenter` |
| `vertical_alignment` | enum | `align_top`, `align_bottom`, `align_vcenter` |
| `font_size_mode` | enum | `fixed_size`, `horizontal_fit`, `vertical_fit`, `fit` |
| `minimum_pixel_size` / `minimum_point_size` | int | fitted font size lower bounds, default 12 |
| `style` / `style_color` | enum / color | `normal`, `outline`, `raised`, `sunken`; default black |

`font.capitalization` changes the displayed text using Unicode case mappings
without modifying its source string. Fitted rendering does not modify the
requested `font.pixel_size` or `font.point_size`.
When the requested font already fits, it is used exactly without a shrink search.
Capitalize keeps internal straight and curly apostrophes within contractions;
word segmentation remains a native heuristic, not a complete ICU word-break engine.

Text measures itself from font metrics and publishes the result as
`implicit_width` / `implicit_height`. Measuring is **synchronous**: it runs
immediately from the `value` / `font` / `wrap_mode` change handlers (and from
`width`'s, when wrapping), not deferred to `polish()`. It only
needs the current `runtime::fonts()`, not the render context, so there is nothing to
gain from deferring it, and the size is always current when read back.

`word_wrap` packs whole words onto a line against the current `width`,
breaking after spaces and tabs; a single word wider than `width` overflows
rather than being split (matching Qt Quick's `Text.WordWrap`).
`wrap_anywhere` breaks at any code point, and `wrap` prefers word boundaries
but splits a word that does not fit on its own line. Line breaking is shared
with `text_edit` (`src/private/text_layout.*`) and positions glyphs with their
font advances, exactly as `drawSimpleText` does. `width` itself
defaults to `implicit_width` (the unwrapped natural width), so wrapping only
takes effect once something constrains `width` below that — an anchor or an
explicit assignment.

### Editable text: `text_input` and `text_edit`

`text_input` (QML `TextInput`) is a single-line editor and `text_edit` (QML
`TextEdit`, plain text only) a multi-line one. Both derive from
`detail::text_editor`, which holds the members the two QML types share and
the whole editing model — selection, undo/redo, clipboard, input-method
preedit, caret blinking and pointer selection. The derived items provide the
layout, hit-testing and painting through protected virtual hooks. All text
positions — `cursor_position`, `selection_start`/`selection_end`, `length`
and the position arguments of the methods — count UTF-16 code units like
QML; internally the text stays UTF-8 and positions inside a code point snap
to its start.

Shared properties:

| Property | Type | Description |
|----------|------|-------------|
| `text` | `string` | content; assigning it clears undo history |
| `color`, `selection_color`, `selected_text_color` | `color` | QML defaults: black, highlight blue, white |
| `font` | `font` | font settings |
| `cursor_position` | `int` | assigning it clears the selection |
| `cursor_visible` | `bool` | follows focus unless read-only |
| `read_only` | `bool` | forbids user edits; selection and copying still work |
| `horizontal_alignment`, `vertical_alignment` | enums | `align_left`, `align_top` by default |
| `select_by_mouse`, `mouse_selection_mode` | `bool`, enum | drag selection by characters or words |
| `persistent_selection` | `bool` | keeps the selection after focus loss |
| `active_focus_on_press` | `bool` | a press gives focus; a touch gives it on release, as QML does on touch platforms, so browsers grant the on-screen keyboard |
| `input_method_hints` | `input_method_hints` flags | QML `inputMethodHints`; the session also gets the implied password (`text_input`) and multi-line (`text_edit`) hints |
| `padding`, `top/left/right/bottom_padding` | `unit` | `padding` assigns all four sides |

Shared read-only observable properties: `length`, `selection_start`,
`selection_end`, `selected_text`, `cursor_rectangle` (local coordinates),
`content_width`, `content_height`, `can_undo`, `can_redo`, `can_paste`
(refreshed on focus and after own clipboard writes, because Circle has no
clipboard change notification), `input_method_composing` and
`preedit_text`.

Shared methods: `clear`, `copy`, `cut`, `paste`, `undo`, `redo`, `deselect`,
`select`, `select_all`, `select_word`, `get_text`, `insert`, `remove`,
`move_cursor_selection`, `position_at` and `position_to_rectangle`.
`editing_finished` is emitted on focus loss. `text_edited`, where present, is
only emitted for user edits (typing, deleting, cut/paste/undo keys), never
for property assignment or editing methods.

A press positions the cursor; with `select_by_mouse` a drag selects, Shift
extends, and `pointer_event::click_count` (the platform's double-click
detection) selects a word on a double press. Undo and redo record each edit
as the replaced byte range rather than a copy of the text, and UTF-16
positions come from a lazily rebuilt per-4-KiB index, so neither grows with
the document size per keystroke. Observers of `cursor_position` and the selection
run on every pointer move while dragging a selection, so they should not scan
the text: the selection length in UTF-16 units is
`selection_end - selection_start`, and `get_text()` extracts a range without a
full scan. Both publish their measured size
(content plus padding) as `implicit_width` / `implicit_height` synchronously
from their change handlers.

`text_input` adds `echo_mode` (`normal`, `no_echo`, `password`,
`password_echo_on_edit`), `password_character` (its first character masks
each code point), `maximum_length` (`32767`; truncates assigned and typed
text), `auto_scroll` (keeps the cursor visible and clips overflowing text),
read-only `display_text` (including preedit), `ensure_visible()`, and the
`accepted` and `text_edited` signals. Enter emits `accepted` and
`editing_finished`; the key event itself stays unaccepted and propagates to
ancestors, as in QML. Assigning `text` moves the cursor to the end, a triple
press selects everything, and masked text cannot be copied or cut; word
navigation treats it as a single word. Validators, input masks, `wrap_mode`,
overwrite mode, cursor delegates and input-method hints are not implemented.

`text_edit` adds `wrap_mode` (`no_wrap` by default, `word_wrap`,
`wrap_anywhere`, `wrap`), `tab_stop_distance` (`80`), `select_by_keyboard`
(`true`), read-only `line_count` and `append()`. Enter inserts a line break
and Tab a tab character unless read-only; Up/Down keep the preferred column,
Page Up/Down move by the visible height, Home/End work on the visual line and
with Ctrl on the whole text. Assigning `text` moves the cursor to the start
and normalizes CR/CRLF line breaks, and a triple press selects the paragraph.
`implicit_width` is the unwrapped natural width; wrapping follows `width`
minus the horizontal padding. The layout is kept per paragraph: after an edit
`text_layout::update()` compares the new text with the previous one and lays
out again only the paragraphs between the first and last changed byte, and
painting skips the lines outside the canvas clip. With 1 MB of text in a
`scroll_area`, a keystroke costs about a millisecond in a release build and a
frame well under one. Rich text (`text_format`, links, HTML),
`text_margin`, overwrite mode, cursor delegates and QML `TextEdit.flickable`
integration are not implemented; scroll a `text_edit` by placing it in a
`flickable` or `scroll_area`, or use `text_area`, which a `scroll_area` keeps
scrolled to the cursor.

### `image`

Displays an image from a file path. Decoding runs during pending `polish()` so
natural dimensions are available to hidden effect sources before capture.

| Property | Type | Description |
|----------|------|-------------|
| `source` | `string` | file path |
| `source_width` | `unit` | loaded image width (read after load) |
| `source_height` | `unit` | loaded image height (read after load) |
| `fill_mode` | enum | stretch (default), aspect fit/crop, tile variants, pad |
| `horizontal_alignment` / `vertical_alignment` | enum | image placement, centered by default |
| `painted_width` / `painted_height` | read-only unit | displayed image extent |

After loading, the source dimensions are published as `implicit_width` /
`implicit_height`, so an `image` with no explicit size renders at 1:1. Unlike
`text`, decoding is deferred to polish; `draw()` also loads as a fallback.

### `border_image`

Nine-slice image, analogous to QML `BorderImage` / CSS `border-image`. Shares
`image`'s file loading, `source_width`/`source_height`, and implicit-size
publication.

| Property | Type | Description |
|----------|------|-------------|
| `source` | `string` | file path |
| `border_left`, `border_top`, `border_right`, `border_bottom` | `int` | source-pixel slice positions (QML's grouped `border.*`, flattened like `rectangle`'s `border_color`/`border_width`) |
| `horizontal_tile_mode` | `tile_mode_t` | `stretch` (default), `repeat`, or `round` — controls the top/bottom edges' and center's horizontal tiling |
| `vertical_tile_mode` | `tile_mode_t` | same set — controls the left/right edges' and center's vertical tiling |
| `smooth` | `bool` | linear filtering when scaled (`true` by default); `false` selects nearest-neighbor sampling |
| `source_width`, `source_height` | `unit` | loaded image size (read after load) |

The four border values cut the source image into a 3x3 grid and, unless the
item is too small to hold them, place the four corners at that same pixel size
in the destination — matching `SkCanvas::Lattice`'s "fixed entries" rule, which
is also QML/CSS's default behavior. If the item is smaller than
`border_left + border_right` (or the vertical pair), both sides of that axis
scale down proportionally rather than overlapping. Corners are never tiled;
`stretch` on both axes uses `drawImageNine`,
while `repeat`/`round` on an edge or the center draws through an
`SkImage::makeShader` tiled shader instead — `repeat` keeps the source's
natural pixel length and clips the last tile, `round` shrinks the tile so a
whole number of copies exactly fill the available length.

### `mouse_area`

Invisible hit-testing overlay. Overlaps any item and captures mouse events.

| Property | Type | Description |
|----------|------|-------------|
| `enabled` | `bool` | whether hit testing is active |
| `contains_mouse` | `bool` | mouse is currently inside |
| `pressed` | `bool` | any button is down |
| `contains_press` | `bool` | button was pressed inside and not yet released |

**Signals:**
- `pressed_changed(mouse_event&)` — QML `MouseArea.pressed(mouse)`, renamed
  because it collides with the `pressed` property (see "Signals that share a
  name with a property"). It is emitted for a press inside the area before
  `pressed` changes, with local coordinates; setting `accepted = false` leaves
  the area unpressed and ignores the rest of that press, so no click follows.
- `clicked(mouse_event&)` — emitted on button-up inside the area
- `released(mouse_event&)`, `press_and_hold(mouse_event&)`,
  `double_clicked(mouse_event&)`, `position_changed(mouse_event&)`
- `wheel(wheel_event&)`, `canceled()`, `entered()`, `exited()`

`press_and_hold_interval` defaults to 800 ms. The `drag` group exposes target,
axis, bounds, threshold, smoothed/filter_children and read-only active state;
movement is mapped into the target parent's coordinate system. Accepted-button
filters and the complete QML propagation/hover contract remain outside this
subset.

`mouse_event` (in `circle/event.hpp`) is the native QML `MouseEvent`: local
`x`/`y`, `button`, `buttons`, `modifiers`, `was_held` and `accepted` (default
`true`); `is_click` carries native click classification. QML's `flags` property
and deprecated `source` are not provided.

---

## 4. Positioning

Two independent mechanisms cover layout, and they compose rather than
overlap:

- **`anchors`** — the primitive. Glues one edge/point of *one* item to a
  point on another item (parent or sibling). Nothing here knows about lists
  of children; it is a pairwise relationship between two items.
- **`positioner`** (`row`, `column`) — arranges a *list* of children in a
  pattern. It has no geometry system of its own: it just calls the same
  `anchors` API on each child, automatically, whenever the child list,
  visibility, or a child's geometry changes.

```
item                    every item owns one `anchors` object,
 └─ anchors             answering "where do MY edges attach?"

positioner : item
 └─ reposition()        writes into each CHILD's `anchors`
                         (a child has no idea it's inside a positioner —
                          from its point of view, something just anchored it)
```

Concretely: if you never use `row`/`column` at all, you can still position
every item by hand with `anchors` alone — that is in fact all a QML `Item`
lets you do without a `Row`/`Column`/`Grid`. `positioner` exists purely to
avoid writing that anchor boilerplate for every child of a list by hand.

### `anchors`

QML-inspired declarative constraint-based layout. Each `item` owns an
`anchors` object, reachable as `item->anchors`.

Six *anchor points*, three per axis:
- Horizontal: `left`, `horizontal_center`, `right`
- Vertical: `top`, `vertical_center`, `bottom`

Binding one of *your* anchor points to a point on another item means: "keep
my point at the same screen position as that point (plus a margin), forever,
reactively". The raw API is one setter per point:

```cpp
enum horizontal_mode { left, horizontal_center, right }; // also vertical_mode: top/vertical_center/bottom

void set_left(item_ptr source, horizontal_mode source_anchor);
void set_horizontal_center(item_ptr source, horizontal_mode source_anchor);
void set_right(item_ptr source, horizontal_mode source_anchor);
// + set_top / set_vertical_center / set_bottom, symmetric on the vertical axis
```

`source` must be the item's direct parent or a sibling (shared parent) — an
`anchors` never has to reason about arbitrary tree distances.

**Example 1 — stretching a child to fit its parent, minus margins:**

```cpp
child->anchors.set_left(parent, anchors::left);
child->anchors.left_margin = 10;
child->anchors.set_right(parent, anchors::right);
child->anchors.right_margin = 10;
// both horizontal anchors are set → child->width is now DERIVED, not
// settable directly: if parent->width == 200, child->x == 10 and
// child->width == 180, and both stay correct as parent->width changes.
```

**Example 2 — chaining one item after another (this is literally what `row`
does for you, see below):**

```cpp
child2->anchors.set_left(child1, anchors::right);
child2->anchors.left_margin = 8;
// only ONE horizontal anchor is set on child2 → its width is untouched
// (whatever it already was, explicit or implicit). Only its position moves:
// child2->x tracks child1's right edge + 8px, reactively.
```

Rules, and why:
- **At most 2 of the 3 anchors may be set per axis.** With 0 or 1 set, that
  anchor only *positions* the item (example 2). With exactly 2 set, the axis
  is *over-constrained* on purpose — position **and** size are both derived
  from the two referenced points (example 1); `width`/`height` can no longer
  be assigned directly on that axis. Setting all 3 is a contract violation
  (`CIRCLE_UB`, currently a no-op — see *Known Inconsistencies*).
- **Only parent or sibling.** Keeps `recalculate_horizontal()` /
  `recalculate_vertical()` a one-hop lookup; there is no anchor resolution
  across arbitrary tree depth.

Convenience methods for the common cases:
```cpp
item->anchors.fill(parent);           // left+right+top+bottom → parent (both axes derived)
item->anchors.center_in(parent);      // horizontal_center + vertical_center → parent
item->anchors.margins = 10;           // sets all 4 margin properties at once
```

Anchors propagate changes reactively through `horizontal_changed()` /
`vertical_changed()` signals: moving/resizing the source item recalculates
every item anchored to it, transitively, synchronously — no polish pass
involved. This is why `x`/`y`/`width`/`height` are always current the moment
you assign an anchor's source, without needing to wait for a render.

> **Implementation note.** `anchors::item_` (a `tracking_ptr` back to the
> owning item) nulls itself from `before_destroyed` and is connected *first*,
> from `item`'s own constructor — before any subclass or owner gets a chance
> to connect to the same signal. This guarantees that by the time later
> `before_destroyed` subscribers run (e.g. `item::insert`'s
> `children_changed` handler), a still-live anchor chain reaching into a
> dying item's `anchors` sees it already neutralized, instead of touching a
> half-destroyed object.

### Attached objects

`item::attached<T>()` returns the item's instance of a QML-style attached type
`T`, creating it on first use: with the item as the constructor argument when
`T` accepts an `item&`, by default otherwise. `T` derives from
`attached_object`; there is one instance per type and item, and it is
destroyed before the item's own members. The older `layout()` accessor
predates this mechanism and stays as it is.

### Layout attached metadata

Every `item` exposes a lazily allocated `layout()` (`layout_attached`)
metadata object corresponding to QML attached `Layout` properties. It exposes
minimum, preferred, and maximum sizes; fill flags; alignment; common and
per-side margins; stretch factors; and row/column span fields. Negative size
hints mean use the QML fallback: zero for a minimum, the item implicit size for
a preferred size, and an unbounded maximum. A negative side margin inherits
`margins`.

Grid row/column default to `-1` (automatic placement); spans default to one.
`grid_layout` provides `columns`, `rows`, `flow`, row/column spacing, layout
direction and uniform cell widths/heights. It observes the same metadata as
linear layouts and owns visible children's position and size.

The metadata has one aggregate change signal so a layout parent needs only one
subscription per child. Because it is allocated on first use, ordinary item
trees pay neither the storage cost nor additional callback edges. The metadata
alone never modifies item geometry.

### `row_layout` and `column_layout`

These are size-negotiating containers corresponding to QML `RowLayout` and
`ColumnLayout`; they intentionally do not derive from `positioner`. Their
shared `linear_layout` engine consumes each visible child’s `layout()` hints,
calculates its own implicit size, and owns the children’s `x`, `y`, `width`, and
`height`. Existing child anchors are cleared when the layout takes ownership,
matching QML’s rule that anchors and layout-managed geometry must not be mixed.

`spacing` defaults to 5. Free or missing space is distributed only between
children whose main-axis fill flag is set, honoring minimum/maximum sizes and
stretch factors. The cross axis supports fill and alignment; rows default to
vertical centering and columns to left alignment. `layout_direction` provides
right-to-left row placement and changes the default horizontal alignment of a
column. `uniform_cell_sizes` gives all visible children a common main-axis
size. Changes are coalesced through the existing deferred `polish()` mechanism.

Grid-specific `row`, `column`, `row_span`, and `column_span` metadata is
consumed by `grid_layout`, not by linear layouts. GridLayout supports automatic
or explicit cell placement, spanning cells, minimum/preferred/maximum size
negotiation, fill, alignment, margins, stretch, RTL and uniform cell dimensions.
Like linear layouts, it clears child anchors when taking geometry ownership
and coalesces changes through deferred polish.

### `positioner`

Base class for items that arrange their children in a fixed pattern — QML's
`Row`, `Column`, `Grid`, `Flow`. As the overview above states, it only
*places* children via their own `anchors`; it does not negotiate their sizes.
That distinction matters if you know QML: **layouts**
(`RowLayout` / `ColumnLayout` / `GridLayout`, which additionally negotiate
who gets how much space via `fillWidth`, `preferredWidth`, stretch factors,
...) are a separate mechanism. Their attached metadata is exposed by every item;
the size-negotiating engines do not derive from `positioner`.
If you don't know QML: just note that a `positioner` never resizes a child to
make it fit — it only ever *moves* children (via a single anchor per axis, as
in anchors example 2), unless a child was independently given two anchors of
its own.

Owns the shared properties `spacing`, `padding`, and the four per-side
paddings (`left_padding`, ...), with `padding` propagating to all four on
assignment. `force_layout()` flushes pending work synchronously, and
`positioning_complete()` is emitted after each completed pass. Subclasses
implement exactly one method:

```cpp
virtual void reposition() = 0; // must be idempotent — see Scheduling below
```

**Worked example — what `row::reposition()` actually does**, annotated
(`column` is the same, transposed to the vertical axis):

```cpp
void row::reposition()
{
    item_ptr before{};
    for (auto& child : children())
    {
        if (!child || !child->visible)
            continue;                       // invisible children take no space

        class anchors& anch = child->anchors;
        if (before)
        {
            anch.set_left(before, anchors::right); // chain to previous VISIBLE child
            anch.left_margin = BIND_EQ(spacing);   // live binding, not a one-shot copy
        }
        else
        {
            anch.set_left(tracking_from(this), anchors::left); // first child → own left edge
            anch.left_margin = BIND_EQ(left_padding);
        }
        anch.set_top(tracking_from(this), anchors::top);       // every child hugs the top
        anch.top_margin = BIND_EQ(top_padding);

        before = child;
    }
}
```

(Simplified: the real `row.cpp` also sets `right_margin`/`bottom_margin` on
every child, via `BIND_EQ(right_padding)`/`BIND_EQ(bottom_padding)`. Those are
currently inert — `right`/`bottom` are never anchored, and a margin only
takes effect once its matching anchor point is set — so they're left out
above to avoid implying children are stretched on those axes.)

The anchor chain this produces for three visible children is exactly anchors
example 2, applied repeatedly:

```
[row.left]      --(left_padding)--> [child0.left]
[child0.right]  --(spacing)-------> [child1.left]
[child1.right]  --(spacing)-------> [child2.left]
```

Each child keeps its own `width`; `row` never sets it. `children_width` /
`children_height` (plain properties on `item`, kept up to date automatically
from the children's positions and sizes) then become this positioner's
`implicit_width` / `implicit_height` — see *Deferred sizing* — so anchoring
the whole `row` to something else sizes it correctly.

#### Scheduling

The contract in one sentence: **`reposition()` runs once, in full, before the
next render, whenever the child list, a child's visibility or geometry, or a
shared spacing/padding property changes** — never incrementally,
never synchronously. Concretely:

```cpp
children_changed.connect(schedule);        // child added / removed
child_visibility_changed.connect(schedule);
child_geometry_changed.connect(schedule);
// schedule == set_polish_needed(), which arms reposition() to run
// from the next polish_tree() pass (see item's "Deferred work" above)
```

`reposition()` must therefore be **idempotent**: it always lays out the
*current* state of `children()` from scratch (as the `row` example does —
no memory of the previous layout), never a delta from the last call. Tests
(and any code needing geometry immediately, without waiting for a render)
call `ensure_polished()` to force the pending `reposition()` to run now.

Two guards protect that contract from itself:

- **`repositioning_` guard.** `reposition()`'s own anchor calls move
  children, which fires `child_geometry_changed` right back at the
  positioner. Running `reposition()` behind `repositioning_ = true` (see
  `positioner::polish()`) suppresses `schedule` for that — moving children is
  the positioner's own doing, not a reason to lay out again. Without it,
  every pass would immediately arm another one and the scene would never
  settle.
- **`implicit_width`/`implicit_height` are assigned *outside* that guard, on
  purpose.** Growing changes the positioner's *own* size, and any sibling
  anchored to it legitimately needs another pass because of that — this one
  case is meant to reschedule.

#### Deferred sizing

`positioner` is the one item type that measures itself in `polish()`, copying
`children_width`/`children_height` into `implicit_width`/`implicit_height`
rather than binding to them reactively. `text`/`text_input`/`text_edit`
measure synchronously instead (see their sections above) — deferring bought them
nothing, since measuring only needs the current `runtime::fonts()`, not the render
context.

Why `positioner` can't just bind: `children_width` is recalculated
synchronously, including from `before_destroyed` while a child is being
removed. A reactive binding would push that size change straight back through
the anchor graph mid-destruction, closing a cycle — parent size ← children
rect ← child position ← parent size — that can recurse until the stack
overflows. Copying once per polish pass, after `cleanup_children()`, breaks
both problems at the frame boundary instead.

Either way, a positioner still sees its children's *final* size before it
runs: synchronous measurers (`text`, `text_input`, `text_edit`) are already
final by the time anything polishes at all, and `polish_tree()` walks children before
parents — so a *nested* positioner's own `polish()` (and thus its implicit
size) is settled before the outer one reads `children_width`/
`children_height`, regardless of nesting depth.

`image` is the one exception: `gfx::image_init()` needs the render context,
so decoding stays in `draw()` and the source dimensions land one frame late.
The scene converges on the next frame, and `property::assign()` being a no-op
when nothing changed stops it there.

A change that feeds *back* into a child — a positioner growing while its own
children are anchored to it — also costs one extra frame, by the same design.
That's the cycle-breaking mechanism above doing its job, not a defect.

### `row` / `column`

Each is one `reposition()` implementation over `positioner` — see the worked
example above for `row`; `column` is identical with the axes swapped
(`top`/`bottom` instead of `left`/`right`). Changes to `spacing` or `padding`
update the already-placed children's margins reactively (`left_margin =
spacing`, etc. are live bindings, not one-shot copies) without triggering a
whole new `reposition()`.

**Invisible children take no space.** A child with `visible == false` is
skipped entirely by the loop above: it gets no anchors from the positioner,
and the next visible child is chained to the previous *visible* one instead.
This matches QML's `Row`/`Column`, and is what makes a `repeater` usable
inside a positioner — see below. The child's own geometry is left untouched;
hiding an item never modifies its `width`.

`children_width`/`children_height` also ignore invisible children.

### `grid`

`grid` adds QML-shaped `rows`, `columns`, `row_spacing`, `column_spacing`, and
`flow` properties. Unset row and column counts use four columns; constraining
one dimension derives the other from the visible item count. Cells use the
maximum width of their column and height of their row, while children keep
their own sizes and are aligned at the top-left of each cell. `left_to_right`
is the default flow and `top_to_bottom` is also supported. Invisible and
zero-sized children do not consume cells. Grid alignment, RTL layout, and
positioner transitions are not implemented yet.

### `flow`

`flow` adds the QML `flow` property with `left_to_right` as the default
and `top_to_bottom` as the alternative. In the default direction it places
children in rows and wraps at an explicitly assigned `width`; in the other
direction it places children in columns and wraps at an explicitly assigned
`height`. The widest or tallest child determines the extent of each completed
line. Spacing and per-side padding participate in both placement and wrap
decisions. Invisible and zero-sized children take no space.

The public type is an alias of `flow_item`. This small implementation detail
allows the C++ object to expose the QML-compatible member name `flow`, which
would otherwise collide with a constructor named `flow`.

Circle properties do not currently expose whether a binding or explicit value
drives them. Consequently, `flow` recognizes a width or height constraint when
that property changes to a value different from its implicit size. Assigning a
constraint exactly equal to the current implicit size is indistinguishable from
the implicit binding and does not enable wrapping. General binding introspection
should eventually replace this narrow heuristic. RTL layout and positioner
transitions are not implemented.

### Writing a new positioner

Subclassing `positioner` for a new arrangement (a `Flow`, say) means writing
one `reposition()` override. Checklist, based on the contract above:

- **Iterate `children()`, skip `!child || !child->visible`.** Positions and
  sizes of invisible children must be left alone.
- **Anchor each visible child with `child->anchors.set_*`**, targeting either
  `tracking_from(this)` (the container's own edge) or a previously-placed
  sibling — exactly as in anchors example 2. Only touch one anchor per axis
  per child unless you deliberately want to also drive that child's size
  (example 1) — most positioners shouldn't, since sizing children is a
  layout's job, not a positioner's (see the QML aside above).
- **Recompute from scratch every call.** Don't try to diff against the
  previous layout; `children()` may have changed shape entirely (insertions,
  removals, visibility flips) between calls, and correctness depends on
  `reposition()` being a pure function of the current child list.
- **Don't call `set_polish_needed()` yourself** from inside `reposition()`.
  The base class already reschedules on every input that should trigger a
  new layout; calling it manually inside the guarded section is a no-op, and
  outside it risks reintroducing the redundant-pass problem the
  `repositioning_` guard exists to prevent.
- **Don't read your own `implicit_width`/`implicit_height` inside
  `reposition()`** expecting the new value — `positioner::polish()` assigns
  them only *after* `reposition()` returns.
- Reuse `spacing`/`padding`/`*_padding` where they make sense; nothing
  requires it, but staying consistent with `row`/`column` keeps the API
  predictable for callers.

`row.cpp` is the shortest complete reference implementation to copy from.

### `repeater<T>`

Instantiates one item per entry of a `list_model<T>` and keeps them in sync
with the model (`rows_inserted`, `rows_removed`, `data_changed`,
`model_reset`). Usually created through the `CHILDREN` macro.

Two design points, both mirroring QML's `Repeater`:

1. **Generated items are children of the repeater's *target*, not of the
   repeater.** The target is the repeater's own parent, set via
   `set_target()`. This is what lets a `repeater` sit inside a `row` or
   `column` and have the generated items participate in positioning.

2. **The repeater itself is `visible == false`.** It stays in the parent's
   child list — so it remains visible in the item hierarchy — but is skipped
   by `row`, `column`, and `grid` positioners and never consumes a spacing slot.

Because the repeater is invisible, items parented *to the repeater* would
never render. `set_target()` is therefore mandatory and asserted.

**Insertion is sibling-relative, not index-based.** Each generated item is
placed with `target_->insert_after(prev, item)`, where `prev` is the previous
generated item, or the repeater itself for model index 0:

```cpp
// row: [ head ] [repeater] [ item0 item1 ... itemN ] [ tail ]
```

Model order therefore matches visual order regardless of what else the target
holds. The repeater does no arithmetic on the target's child list and never
has to flush the target's pending state — it knows nothing about the target
beyond `insert_after()`.

---

### `list_view<T>` transitions

`list_view_base::add_transition` and `displaced` are tracking references to native
`transition` objects. Keep the transition owner alive while it is assigned.
The QML `add` transition is named `add_transition` in C++ to leave the inherited
`item::add<T>()` and declarative child construction available.
`transition::animate(&item::opacity, 0.f, 1.f, 150)` adds a typed numeric
animation specification; multiple specifications play in parallel. Insertions
animate new instantiated delegates through `add_transition`; surviving instantiated
delegates moved by model insertion/removal use `displaced`, with their previous
geometry available as the starting point. This remains a recycled, fixed-cell
typed list, not the complete QML view-transition engine or a general animation
group/state system.

Transitions preserve property bindings. Animated opacity and scale are temporary:
completion or cancellation restores their original values, or the latest value
requested by a binding during playback. Other animated properties retain their
endpoint unless a newer value was requested during playback. Unanimated properties
are untouched. A transition temporarily takes precedence over an attached Behavior;
ordinary Behavior handling resumes afterwards. Changing ListView cell geometry
retargets an active transition from the delegate's current position.

## 5. Simple Types

### `unit`

```cpp
using unit = float;
```

All coordinates, sizes, margins — floating-point pixels.

### `color`

RGBA, 8 bits per channel. Implicit construction from `uint32_t` RGB hex:

```cpp
color c = 0xff6b35;          // r=255, g=107, b=53, a=255
color c2{80, 120, 200, 128}; // explicit RGBA
```

Named constants: `black`, `white`, `red`, `green`, `blue`, `cyan`, `magenta`,
`yellow`.

Helper: `argb(uint32_t)` for 0xAARRGGBB encoding.

### `gradient`

Linear gradient with ordered stops. Orientation: `none`, `vertical`,
`horizontal`.

```cpp
gradient g{gradient::vertical, {
    gradient_stop{0.0f, 0x000000},
    gradient_stop{1.0f, 0xffffff},
}};
```

Stops are stored in a `std::set<gradient_stop>` (sorted by position).

### `font`

Font descriptor with reactive properties: `family`, `point_size`, `pixel_size`,
`bold`, `italic`, `underline`, `strikeout`, `weight`, `capitalization`.

Emits its own `value_changed(const font&)` signal (not a `property<font>`).

### `easing_curve`

```cpp
using easing_curve = float (*)(float);
```

A plain function pointer from `[0,1]` to `[0,1]`. All easing functions are
`constexpr` lambdas in `namespace circle::easing`.

Available families: `linear`, `in/out_quad`, `in/out_cubic`, `in/out_quart`,
`in/out_quint`, `in/out_expo`, `in/out_circ`, `in/out_back`, `in/out_elastic`,
`in/out_bounce`, plus `source`, `target`, `jump`.

---

## 6. Application and Window

### `runtime`

Thread-affine, platform-neutral lifetime and clock for one Circle object graph.
It owns the font database, shortcut registry, deterministic timers and current
animation driver. Construction installs `manual_animation_driver` and does not
initialize SDL.

**Host-loop API:**

- `advance(milliseconds)` advances timers and manual animations;
- `state()` reports continuous-frame demand and the next timer deadline;
- `wake_requested` tells a sleeping host that scheduling changed;
- `continuous_render_changed(bool)` reports paced-frame transitions;
- `request_continuous_frames()` returns a balanced RAII token;
- `install_animation_driver()` replaces the driver.

Only one runtime may be current on a thread. Circle objects must not outlive it.

### `application`

SDL-backed convenience runtime. It derives from `runtime`, optionally owns SDL
initialization/shutdown, owns the native SDL event loop in `exec()`, and
schedules its non-owning `windows_` registry. `before_frame` remains the
native continuous-frame hook. Legacy request/release methods retain compatibility
by storing `continuous_render_token` instances.

```
continuous requested                 reactive / idle
─────────────────────────────────   ──────────────────────────────
poll all queued events              wait for event or timer deadline
advance runtime clock               drain queued events
before_frame()                      advance runtime clock
for each window: redraw()           for each window: render_if_dirty()
```

External hosts use `runtime` directly and never call `application::exec()`.
### `scene`

Logical host of an item tree, independent of any platform window
(`include/circle/scene.hpp`). It owns:

- `width`, `height`, `theme`, `content_item` and `overlay`
  (`ptr<scene_content_item>`), plus a private root rendering both;
- focus, hover, item mouse grab and pointer-handler grab state, with input
  routing reachable through focused `send_pointer_event()`, `send_wheel_event()`,
  `send_key_event()`, `send_text_input_event()`, and
  `send_input_method_event()` entry points using native-free payloads;
- invalidation: `request_update()` ends here, `update_pending()` reports it and
  `update_requested` fires once per up-to-date → pending transition;
- the frame algorithm: `render(target, options)` polishes, clears the pending
  flag, then asks the `render_target` for a frame, clears to the theme
  background (or transparent / preserved), renders the root and ends the frame.
  `render_if_needed()` skips clean scenes. A target that cannot begin a frame
  or an exception leaves the scene pending; a nested render returns `busy`;
  changes made while painting keep the scene pending for the next frame;
- virtual cursor, text-input-area and clipboard hooks, no-ops unless a host
  overrides them. Built-in text editing uses these services without depending
  on SDL.

Items find their scene through the parent chain (`item::scene()`);
`item::window()` returns `scene()->as_window()` and is `nullptr` offscreen.
Moving or detaching a subtree clears focus, hover, item grabs and pointer-handler
grabs still registered in the old scene. Conversely, `focus = true` assigned
while an item is outside any scene is adopted when its subtree enters one: the
last such item in tree order becomes the scene's focus item and receives
`item::on_focus_adopted()` (text editors start text input there), because
`focus` itself does not change at that moment.

```mermaid
classDiagram
    direction LR

    class object
    class item
    class scene_content_item
    class pointer_handler
    class tap_handler
    class runtime
    class application
    class scene
    class window
    class host_scene
    class render_target {
        <<abstract>>
        #begin_frame(context) bool
        #end_frame(context)
        #abort_frame(context)
    }
    class raster_target
    class texture_target
    class external_opengl_target
    class external_opengl_device
    class window_sdl_target {
        <<private>>
    }
    class HostFramework

    object <|-- item
    object <|-- pointer_handler
    item <|-- scene_content_item
    pointer_handler <|-- tap_handler
    runtime <|-- application
    scene <|-- window
    scene <|-- host_scene
    render_target <|-- raster_target
    render_target <|-- texture_target
    render_target <|-- external_opengl_target
    render_target <|-- window_sdl_target

    item o-- item : visual children
    item o-- pointer_handler : attached handlers
    scene *-- scene_content_item : root/content/overlay
    scene ..> runtime : timers/fonts/animation
    scene ..> render_target : render(target)
    window *-- window_sdl_target : SDL presentation
    external_opengl_target o-- external_opengl_device : borrowed GL device
    HostFramework *-- host_scene
    HostFramework *-- external_opengl_device : owns context
    HostFramework *-- external_opengl_target : supplies FBO
```

For the currently supported embedding path and its limitations, see
[Integrating Circle with an external framework](external-framework-integration.md).


`embedded_view` is the facade over this same graph for ordinary frame-driven
native GL hosts. It privately owns one runtime and scene, discovers the current
FBO, and delegates to `external_opengl_target`; the explicit types below remain
public for advanced integrations.
### `render_target`

A destination for scene frames (`include/circle/render_target.hpp`). Its
protected `begin_frame(gfx::context&)`, `end_frame()` and `abort_frame()`
are called only by `scene`. `abort_frame()` balances a successful begin when
painting or submission fails. Public implementations:

- `raster_target` — CPU pixels in `rgba8888_premultiplied` layout, either
  owned (logical size × DPR) or wrapping caller memory with explicit row bytes;
- `texture_target` — a GPU surface on Circle's owned render device, with an
  opaque texture result and explicit readback;
- `external_opengl_target` — FBO 0 or a nonzero host-owned native
  OpenGL/OpenGL ES framebuffer on an `external_opengl_device`, with explicit
  pixel size, DPR, samples, stencil, origin, state callbacks and invalidation.

`window` renders through a private SDL target that wraps native acquire,
submit and presentation. External targets submit Circle work but never present.

### `window`

A `scene` presented in an SDL3 window and scheduled by `application`. It adds
`screen`, renderer diagnostics, `snapshot()`, vsync and SDL cursor/text-input
services; `width`/`height` also drive the native window size.

For custom window chrome, `window(w, h, true)` creates a borderless native
window on either renderer. `borderless()` reads SDL's current decoration flag;
`set_borderless(bool)` changes it and reports whether SDL accepted the request
and its flag matches the requested value. Unsupported changes (for example with
the dummy video driver) return false. These are Circle-native convenience APIs,
not an implementation of Qt's full `Window.flags` bitmask. Call them on the
runtime owner thread. On browser hosts the canvas has no native decorations.

`set_system_move_hit_test(predicate)` installs an SDL-native draggable-region
test and returns whether the video backend supports it. The predicate receives
window-local logical coordinates (not physical pixels), and returns true only
for the custom title bar's draggable parts. Exclude buttons and other interactive
controls. SDL/compositor consumes input in these regions to move the window;
Circle mouse handlers must not also call `start_system_move()` there.
On backends supporting `start_system_move()`, a successful request cancels the
current Circle pointer sequence, including a press whose callback is still
running. The gesture is not left waiting for a release consumed by the window manager.

```cpp
circle::window view{800, 600, true};
const bool supported = view.set_system_move_hit_test([](circle::point p) {
    return p.y >= 0 && p.y < 32 && p.x >= 0 && p.x < 700;
}); // leaves the rightmost 100 units for title-bar buttons
```

Install the predicate before mouse input, not from a press handler. This works
on Wayland via SDL's `xdg_toplevel_move`/libdecor integration: SDL supplies the
seat and input serial that cannot be obtained through its public API for a later
`start_system_move()` request. The latter still returns false on Wayland. Pass
an empty function to remove the test. Registration failure restores the previous
predicate; dummy/browser hosts may report unsupported. The predicate runs during
native event processing: keep it fast, without allocations or scene/window
mutations, and do not outlive any references it captures. Exceptions are contained
at the SDL boundary and produce normal input rather than a move request.

### `screen`

Each window owns one QML-shaped, read-only `screen` property group. It exposes
current and virtual desktop geometry, usable desktop size, display name,
orientation, device pixel ratio, and pixel-density values. `window` refreshes
it after SDL display, window-display, and display-scale events. This keeps the
values observable without introducing a global screen singleton or an attached-
property runtime.

SDL3 does not expose portable manufacturer, model, serial number, or physical
DPI queries. Those identification strings therefore remain empty, while
`pixel_density` currently uses the same 96-DPI-scaled estimate as
`logical_pixel_density`; this limitation is visible in the public contract.

**Signal:** `frame_rendered` — emitted after a non-snapshot frame has been
submitted (the window target also presents it).

The default renderer uses Ganesh/OpenGL for the window, layers, and effects,
with raster fallback. See [GPU Rendering](gpu-rendering.md) for backend selection,
resource lifetime, DPR, recovery, and hardware integration tests.
(equivalent to Qt's `QQuickWindow::frameSwapped`)

**Internal state:** inherited `update_pending_` scene state, `resized_` flag

**Private methods (framework-internal):**
- `render_if_dirty()` — renders only if dirty (reactive mode)
- `redraw()` — unconditional full scene render (continuous mode)
- `set_vsync(bool)` — forwards to `gfx::set_vsync`
- `set_focus(item*)` — manages focus transfer

---

## 7. Animation System

### `animation_driver`

Abstract runtime-owned base managing cancellable animation registrations. Each
tick visits the initial range safely: removals are deferred, and animations
created/restarted during a callback become eligible on the next tick.

**Implementations:**

| Driver | Tick source | Use |
| --- | --- | --- |
| `manual_animation_driver` | `runtime::advance(delta)` | default; native and foreign loops |
| `timer_driver` | a runtime `timer` | optional fixed-period ticking |
| `vsync_driver` | `application::before_frame` | optional SDL-window pacing |

`animation_driver::instance()` resolves through
`runtime::current_required().animation_driver()`. A running driver contributes
to `runtime::continuous_frames_requested()`, so external hosts know when to
schedule paced ticks.

```cpp
circle::runtime runtime;
runtime.advance(frame_delta); // advances the default manual driver
```

`application` uses the same default manual clock and advances it from its SDL
loop. `vsync_driver` is application-only because it controls native window
vsync and the `before_frame` signal.

### `number_animation`

Animates a `property<unit>` over time using an easing curve.

| Property | Type | Description |
|----------|------|-------------|
| `from` | `unit` | start value (default: target's current value) |
| `to` | `unit` | end value |
| `duration` | `int` | milliseconds (default: 250) |
| `easing` | `easing_curve` | default: `linear` |
| `loops` | `int` | -1 = infinite, default: 1 |
| `running` | `bool` | **writable** — set `true` to start, `false` to stop |

`running = true` initiates the animation (captures `from`/`to` values, adds to
driver). `running = false` removes from driver. `start()` / `stop()` are
convenience wrappers.

**Signal:** `finished` — emitted when the last loop completes

`from` is NaN until explicitly assigned, allowing `from = 0` to differ from an
unset start value. `animation` is the common base for numeric animations, groups
and typed actions. `sequential_animation` and `parallel_animation` own children added with
`append(ptr<animation>)` or `add<T>()`, support nesting and loops, and use one
top-level driver registration. Sequential groups carry unused tick time into
the next child; parallel groups wait for all children. See
[Native animation groups](animations.md) for ownership, cancellation and limits.

`property_action<T>` assigns its typed `value` immediately at the start of its
step and supports tracked `set_target(property<T>&)`. It is not an interpolation
or a numeric duration-zero workaround. It can run standalone or in a group;
string-based target lookup and state restoration are not implemented.

### `behavior`

`object::behavior_on(property<unit>&, ptr<number_animation>)` attaches a
controller that owns the supplied animator and restarts it on new requested
values. It controls `from`, `to` and playback while preserving duration,
easing, loops and animator identity. The source binding survives animation
samples; ordinary assignments still remove the binding but retain Behavior.

Behavior is stored separately from visual children. It uses reactive-cpp's
property interception/publication capability and cancels on target destruction.
See [Behavior](behavior.md) for API, lifetime rules, local dependency setup and
the experiments showcase's Behaviors tab.

---

## 8. Timer

`timer` is an `object` that wraps an SDL timer callback. The callback runs on
an SDL timer thread; it posts a circle event to the main event queue, which is
dispatched on the main thread.

| Property | Description |
|----------|-------------|
| `interval` | ms between triggers |
| `repeat` | fire repeatedly or once |
| `running` | read-only after start/stop (TODO: make writable like number_animation) |
| `triggered_on_start` | fire immediately when started |

**Signal:** `triggered`

---

## 9. Declarative Component DSL

Native C++ construction remains the baseline equivalent of QML `Component`
and `Loader`: use `make_ptr<T>()`, an owning `ptr<item>`, ordinary control flow
and a lambda factory. Add the tracking pointer with `item::add()`; releasing
the owner destroys the instance. A wrapper is not required for this pattern.

The current API also includes optional `component` and `loader` adapters.
`component` stores a factory returning an owned `ptr<item>`. `loader` accepts
that factory through `source_component`, owns its loaded child and exposes
`active`, `asynchronous`, read-only `item`/`status`/`progress`, and `loaded()`.
Status is `null`, `loading`, `ready` or `error`. `set_component<T>(setup)`
creates and retains a factory; externally assigned factories require their
own owner. Loaded geometry follows the Loader size, with the child's natural
size supplying the Loader's implicit size.

`asynchronous = true` defers factory invocation to `polish()` on the runtime
owner thread; it does not perform background incubation. There is no QML
interpreter, URL `source`/`setSource()` loader or incremental resource progress
(progress is 0 before creation and 1 on success). Actual background resource
preparation still needs a separate async service.

```cpp
auto dynamic_view = root->add<loader>();
dynamic_view->set_component<rectangle>([](rectangle& child) {
    child.width = 160;
    child.height = 80;
});
```

`COMPONENT` can derive from another `COMPONENT`, including multiple levels of
`BODY` and `DECLARE`. Each BODY uses its explicit component type and runs after
its base constructor/body. Declared-child lookup is a free template helper,
not an inherited CRTP member, so no duplicate `component_t` bases are introduced.
Derived bodies can configure inherited public children and reuse their protected
DECLARE tags in CHILD without allocating a second child. A derived component
without its own BODY uses its ordinary C++ default constructor.
Use qualified type names when an inherited property hides a type name, for example
`CHILD(circle::text, caption)` inside a component derived from `circle::text`.

The macros in `declarative.hpp` define reusable self-contained components in a
QML-like style:

```cpp
COMPONENT(rectangle, button)
{
    property<std::string> label;
    DECLARE(text, lbl);

    BODY(button)
    {
        root->color = 0x2a2a2a;
        CHILD(text, lbl)
        {
            obj.value = BIND_EQ(root->label);
        }
    }
};
```

**Macros:**

- `COMPONENT(base, name)` — declares a struct inheriting from `base`;
  another COMPONENT is a valid base

- `DECLARE(type, name)` — pre-allocates an owned child to avoid double-allocation
  when the same name is used in `CHILD`; the child is a public member, so code
  outside the component can reach it

- `BODY(name)` — declares a `static` constructor body method and a local-to-the-
  class `component_t = name` alias; inside it:
  - `root` — `tracking_ptr<component_t>` pointing to the component being constructed;
    use `root->prop` to access component properties and declared children
  - `obj` — reference to the item currently being configured (the innermost `CHILD`
    target, or the component itself at top level)
  - `anchors` — `anchors&` of the current `obj`

- `CHILD(type, name)` — adds a child of `type` to the current `obj`; if `name` was
  previously `DECLARE`d, reuses that allocation; opens a scope where `obj`, `parent`,
  and `anchors` are rebound to the new child. `type` may also be a non-item
  `object` such as a pointer handler or `timer` (see `item::add<T>()`); it is
  owned by the current `obj` and has no `anchors` or children; a `DECLARE`d one
  without a default constructor is created by its `CHILD` block
  - `parent` — `tracking_ptr<ConcreteParentType>` to the enclosing item

- `CHILDREN(model, type)` — creates a `repeater<T>` on the current `obj` and
  instantiates one `type` per entry of `model`; the block is re-run for every
  entry, with `model` bound to that entry's value and `index` to its position.
  Generated items become children of the enclosing `obj`, so a `row` or
  `column` lays them out directly — see `repeater<T>` in section 4.

**`c_body` is `static`**, so accidental use of base-class members via `this` is
a compile error. All component state is accessed explicitly through `root->`.

**Scope variables summary inside a `CHILD` block:**

| Name | Type | Refers to |
|------|------|-----------|
| `root` | `tracking_ptr<component_t>` | the component being constructed |
| `obj` | `type&` | the current child |
| `name` | `tracking_ptr<type>` | same child, as tracking pointer |
| `parent` | `tracking_ptr<ParentType>` | the enclosing item |
| `anchors` | `anchors&` | `obj.anchors` |

---

## 10. Event System

```
event_type::pointer       — mouse, touch, or pen transition
event_type::wheel         — logical position plus pixel/step delta
event_type::key           — logical key, scan code, modifiers, repeat state
event_type::text_input    — owned committed UTF-8 text
event_type::input_method  — owned UTF-8 composition and selected range
event_type::timer         — timer fired
event_type::user          — custom user-posted event (void* data1, data2)
```

The types in `circle/event.hpp` contain no SDL structures. A host normally
calls the matching `scene::send_*_event()` method. Pointer and wheel positions
are logical scene coordinates; routing performs hit testing, grabs, bubbling,
focus delivery, and shortcut matching.

`circle/sdl_input_adapter.hpp` is the platform-boundary adapter used by
`window`. It copies SDL mouse, touch, pen, wheel, key, text, and editing
events into Circle values. SDL window lifecycle stays in `window`, while
Circle timer/user events are delivered to registered `object` handlers by
`application`.

Keyboard presses first pass through the application shortcut registry, before
they bubble from the focused item through its visual parents. `shortcut` is a
non-visual `object` with QML-shaped `sequence`, `sequences`, `enabled`,
`auto_repeat`, `context`, `native_text`, and `portable_text` properties plus
`activated` / `activated_ambiguously` signals. `window_shortcut` is the default;
`application_shortcut` accepts a matching press from every Circle window. A
collision emits `activated_ambiguously` on every matching shortcut and consumes
the press.

Construction deliberately takes a `scene&`: Circle has no parent tree for
non-visual `object` instances, so the owner cannot be inferred as it is from a
QML declaration. The current parser accepts one portable text chord such as
`Ctrl+Shift+S` (or a list of such chords). Standard-key enums, multi-stroke
sequences, and platform-specific native-text translation remain future work.

---

## 11. Data Flow Summary

```
[Circle SDL application]                    [External framework]
SDL events                                  Qt/Godot/SDL/custom events
  ↓                                           ↓
application/window SDL adapter              host input adapter
  └──────────────────────┬────────────────────┘
                         ↓
scene::send_*_event() → item routing / focus / pointer handlers
                         ↓
property changes → item::redraw() → scene::request_update()
                         ↓ update_requested
              ┌──────────┴──────────┐
              ↓                     ↓
application::exec()              host event loop
runtime::advance(delta)          runtime::advance(delta)
window::render_if_dirty()        scene::render_if_needed(target)
              └──────────┬──────────┘
                         ↓
       shared scene polish + item/layer/effect render path
                         ↓
      SDL target presents      external target submits; host presents
```

---

## 12. Known Inconsistencies

- **`timer::running` is not writable** — unlike `number_animation::running`
  which was refactored to start/stop on assignment, `timer` still requires
  calling `start()` / `stop()` explicitly.

- **`image::source_width/source_height` semantics** — documented as "read-only"
  in comments but are plain writable `property<unit>`. No enforcement.

- **`CIRCLE_UB` is a no-op** — anchor constraint violations (e.g. setting left +
  right + horizontal_center simultaneously) are silently ignored.

- **No binding-loop detection** — QML reports "binding loop detected" and stops.
  Here a cycle is followed until it happens to converge, and the outcome depends
  on its direction:
  - *contracting* — a child with two horizontal anchors inside a padded
    positioner silently collapses to width `0` (`calc_width()` clamps
    negatives);
  - *expanding* — binding a parent's size to `children_width` while a child is
    anchored to that parent's `right` recurses synchronously without bound and
    overflows the stack.

  This is the second reason `positioner` copies the children rect in `polish()`
  instead of binding to it: deferring breaks the cycle at the frame boundary.

- **`font::value_changed`** is a hand-written `signal<const font&>`, not a
  `property<font>`. This breaks the uniform property pattern and cannot be used
  with `BIND`.

- **Single-window vsync** — `set_vsync` applies only to `windows_.front()`.
  Multi-window rendering with vsync is not correctly handled.

- **`item` has two child vectors** — `owning_items_` (vector of `ptr<item>`)
  and `children_` (vector of `tracking_ptr<item>`). Children added via
  `add(item_ptr)` do not land in `owning_items_` and must be kept alive by the
  caller. Children added via `add<T>()` go into `owning_items_` and are
  auto-managed.

- **`insert_after()` is a linear scan** — inserting *n* children one by one
  costs O(n²) pointer comparisons. Cheap per step, but a positioner filled
  from a large model pays for it. The anchor rebuild itself is *not* affected:
  deferred polishing coalesces a batch of insertions into a single O(n)
  `reposition()` pass.

---

## 13. Missing Features

- **Clipping / masking** — `item` has a `clip` property that clips both
  rendering and mouse event delivery to the item's bounds. Arbitrary shape
  masking (e.g. rounded-rect clip) is not supported.


- **State machine** — no State/PropertyChanges/AnchorChanges or state-matching
  transition system. This is intentionally represented by explicit bindings for
  the current use cases, not a pending requirement for this delivery. Native
  numeric transitions support Popup and ListView; see
  [native state substitutes](qml-native-patterns.md#states-explicit-bindings).

- **HiDPI platform coverage** — window/framebuffer and offscreen DPR handling is
  implemented; multi-monitor scaling and suspend/resume need additional platform
  testing beyond the current Linux/X11 and synthetic DPR checks.

- **Async image loading** — decoding is synchronous during polish (with a draw
  fallback), blocking the runtime/render thread. Loader's deferred factory
  creation does not provide background resource loading.

- **Drag and drop** — internal drags, drop areas and drops from other
  applications are implemented (see section 2), but dragging out of the
  application to other programs is not: SDL cannot start platform drags.
  External drags expose their files or text only on drop.


- **Qt shader packages** — native `shader_effect` supports SkSL fragment
  shaders, not Qt `.qsb` packages or custom vertex shaders.

- **Theming / styling** — no global style system.

- **Layout sizing** — `row` and `column` remain positioners; `row_layout`,
  `column_layout` and `grid_layout` negotiate sizes using attached metadata.

- **RTL / BiDi text** — not supported.

- **Translations** — there is no `tr()`-style mechanism. Built-in strings,
  such as the text context menu labels and the dialog button texts, are
  English only. Library localization is planned for future work; application
  strings can temporarily bind to an application-owned language/dictionary.
  See [translation bindings](qml-native-patterns.md#translations-temporary-application-bindings).

- **Text context menu** — opens on a right press or a touch hold; there is no
  Menu key or Shift+F10 trigger. The menu cannot be replaced or extended and
  has no Undo and Redo items.

- **Web text input** — the hidden DOM element holds a one-space placeholder
  instead of the text around the cursor, so on-screen keyboards get no context
  for autocorrection, suggestions or capitalization. iOS Safari, which shows
  the keyboard only for focus set during a user gesture, is not handled. The
  element is placed assuming scene units equal CSS pixels.

- **Web clipboard** — SDL 3.2 has no system clipboard support under
  Emscripten. While a text editor has focus, Ctrl/Cmd+C, X and V go through
  the browser's copy, cut and paste events, and any `set_clipboard_text` also
  writes through the asynchronous Clipboard API, which needs a secure context
  (HTTPS or localhost). Paste in the context menu reads through
  `scene::request_clipboard_text`, which a browser window answers
  asynchronously with the Clipboard API; the browser may ask for permission,
  and a refused or unavailable read falls back to the application's own
  clipboard. Paste stays enabled there because the browser does not report
  whether the clipboard holds text.

- **Input method hints coverage** — window hosts map hidden text, sensitive
  data, capitalization, predictive text, multi-line and the digits, number,
  dialable, e-mail and URL character sets. Date, time, `prefer_*` other than
  `prefer_uppercase`, `latin_only`, `no_edit_menu` and `no_text_handles` have
  no effect, and SDL has no URL input type. `embedded_view` passes only text
  input activity to its host, not the hints.

- **Declarative non-item children** — `CHILD` and `DECLARE` construct non-item
  objects from their parent item or by default. Objects that need a scene,
  such as `shortcut`, cannot be declared this way.

- **Animation for non-unit types** — only `property<unit>` can be animated.
  No `color_animation`, `string animation`, etc.

- **External-host pointer concurrency** — a scene routes one active pointer
  sequence at a time. A simultaneous second touch or pen sequence is rejected;
  full multi-touch routing is not implemented.

- **External rendering backends** — borrowed GPU rendering supports native
  OpenGL/OpenGL ES and direct output to a host-owned FBO only. Borrowed WebGL,
  Vulkan, Metal, Direct3D, exported native Circle textures and adoption of an
  existing native window are not implemented.

- **External-host threading and presentation** — one runtime/object graph is
  bound to one thread. Scene mutation, input, rendering and external GL device
  destruction are single-threaded. The host owns frame scheduling, wake-up,
  presentation and the GL state covered by its save/restore callbacks.

- **Windowless Circle-owned GPU targets** — `texture_target` uses Circle's
  SDL/OpenGL device and requires the SDL video subsystem. A non-SDL host must
  use `raster_target` or provide an `external_opengl_target`.

---

## 14. Themes and GUI Controls

### Window themes

Each `window` owns a reactive `property<circle::theme> theme`, initialized
with `light_theme()`. `dark_theme()` provides the second built-in palette.
`theme` is a value object containing semantic colors and shared metrics, so a
customized theme can be made without subclassing:

```cpp
auto compact = dark_theme();
compact.control_height = 30;
compact.accent = 0xe36a2e;
compact.animations_enabled = false; // reduced-motion variant
window.theme = compact;
```

Assigning a theme recursively notifies the content tree and requests a new
frame. Adding or moving a subtree into a window sends the same notification,
so controls update their implicit geometry and paint from the destination
window. There is no process-global control theme; separate windows may use
different themes.

### Control motion

Control animation is a style concern, matching Qt Quick Controls: logical
state changes immediately, while the style may interpolate its visual
representation. The window theme therefore carries `animations_enabled` and
short, medium, and indeterminate-progress duration tokens. Both built-in
themes enable motion by default. A custom reduced-motion theme sets
`animations_enabled = false`; controls then settle directly at their target
appearance and do not leave background animation timers running. Non-positive
durations have the same effect for the corresponding transition.

The default Circle style animates the Switch thumb, the CheckBox check mark,
the RadioButton dot, the TabBar selection indicator, and the indeterminate
ProgressBar segment. TabBar changes `current_index` and checked state
immediately, animates only the indicator position, and snaps its width to the
new tab, following the Material style's highlight behavior. Directly
manipulated values (Slider and ScrollBar position) deliberately track the
pointer without lag, and ordinary button/field hover and press colors remain
immediate. This is consistent with QML's style-dependent model: for example,
the Basic style minimizes transitions, while Material adds indicator color,
scale, and ripple effects. Color interpolation and ripples remain outside the
default style until Circle gains animation support for non-`unit` values and a
reusable ripple primitive. Popup enter/exit uses native numeric transitions.
StackView page transitions are still deferred because they require
transition-aware lifetime/navigation state,
not merely a paint-time interpolation.

### Scene and overlays

A scene (and therefore every window) renders a private root with two
full-size children. `content_item` contains normal application content;
`overlay` is rendered last and hit-tested first. `item::map_to_scene()`
(`map_to_window()` is a forwarding alias) is the inverse of
`map_to_local()` and includes ancestor transforms and flickable scroll offsets,
so a popup can leave a clipped subtree without changing its visual anchor.

`popup` moves itself to the overlay when opened. Its backdrop implements
outside-click dismissal and modal input blocking, while the popup saves and
restores the scene focus item. `open_at()` and `open_below()` constrain popup
geometry to the scene and flip an anchored popup above its anchor when there
is insufficient space below.

### Control hierarchy

```
item
├── control                       — hover, press, focus and theme plumbing
│   ├── abstract_button           — activation and optional checked state
│   │   ├── button / check_box / radio_button / switch_control
│   │   ├── menu_item
│   │   └── tab_button
│   ├── slider / progress_bar / scroll_indicator / scroll_bar
│   ├── spin_box / double_spin_box / combo_box
│   ├── separator / group_box / tab_bar / stack_view
│   └── popup
│       ├── menu
│       ├── tool_tip
│       └── dialog
├── text
│   └── label
├── text_input
│   └── text_field            — through detail::text_control<text_input>
│       └── password_field
└── text_edit
    └── text_area             — through detail::text_control<text_edit>
```

`control::hovered` and `control::pressed` are reactive presentation states.
Controls are mouse targets only while effectively enabled; disabling a
control also clears transient state. Mouse press gives focus. Buttons and
selection controls activate on a left-button release inside the control, or
with Space/Enter while focused. A release outside cancels activation.

`abstract_button` exposes `text`, `checkable`, `checked`, `clicked`, and
`toggled` (without a payload, and only after interactive state changes).
`button` adds QML-compatible `flat` and `highlighted` flags. A flat button
omits its surface and border at rest but retains hover, press, and focus
feedback. A highlighted button uses the theme accent plus the semantic
`foreground_on_accent` color, so custom and built-in light/dark themes can
retain legible text without hard-coded foreground colors.
`check_box` and `switch_control` are checkable by default.
`radio_button` never toggles itself off and clears sibling radio buttons in
the same `group`; the empty group is the default sibling group.

`text_field` derives from `text_input` and `text_area` from `text_edit`, as
QML `TextField` derives from `TextInput` and `TextArea` from `TextEdit`, so the
complete editor surface is available directly. Both go through
`detail::text_control<Editor>`, which adds the members the two controls
share — `placeholder_text`, `placeholder_text_color`, `hover_enabled` and
read-only `hovered` — and paints the themed background and the placeholder.
As in the QML Basic style, the background keeps the theme's `surface` color
on hover and press; only the border changes, to mark focus.
The editor's `color`, selection colors, placeholder color, font pixel size and
padding follow the window theme until they are assigned explicitly. The
placeholder starts where the first character would and stays visible while
focused, as in the QML Basic style. As there, the fields' implicit width is
the background width (180 or 220) whatever the text, so typing never resizes a
layout, while `text_area` takes the larger of its 200-unit background and the
content plus padding. The implicit height is the larger of `control_height`
and the content plus padding. `text_field` centers its line
vertically; `text_area` keeps QML's top alignment and adds the theme's
`item_spacing` as vertical padding. The QML `pressed`, `released` and
`press_and_hold` signals, `focus_reason` and replaceable backgrounds are not
implemented.

A right press, or holding a finger still for 0.8 s, opens a built-in context
menu with Cut, Copy, Paste and Select All, enabled from the selection,
`read_only`, `can_paste` and the echo mode (no Cut or Copy for hidden text). A
press outside the selection moves the cursor there first; a touch hold also
selects the word under the finger. Moving the finger more than 10 pixels or
lifting it earlier cancels the hold. The editor keeps its selection while the
menu has focus, as Qt does for popup focus changes. The menu is not
replaceable yet.

A `text_area` added with `scroll_area::add_content()` is attached to the area
the way a QML `ScrollView` attaches its `TextArea` through `TextArea.flickable`:
its width follows the viewport (or its implicit width when not wrapping, so
long lines scroll horizontally), the area's content width also covers
`content_width`, so a word too long to wrap scrolls horizontally too, its
height is at least the viewport height, the scroll position follows
`cursor_rectangle`, the background stays fixed over the viewport, and Page
Up/Down move by the viewport height. This attachment happens only through
`scroll_area`; a `text_area` inside a plain `flickable` is not attached.
`password_field` adds a reveal action, switches `echo_mode` between `password`
and `normal`, and reserves right padding for its button.

`slider` and `progress_bar` use `from`, `to`, and `value`, including reversed
ranges. Both clamp values into the range. ProgressBar publishes read-only
`position` and `visual_position`; they are currently equal because inherited
right-to-left mirroring is not yet part of `control`. Its `indeterminate` mode
animates a clipped themed segment with a timer that starts only after the bar
enters a window and stops when the mode is disabled or the item is detached.
Slider pointer and keyboard edits respect `step_size` (zero selects a continuous
pointer value and a default keyboard step) and emit `moved` only for
user-originated changes.

`combo_box` accepts a `std::vector<std::string>` model and exposes
`current_index`, `current_text`, `popup_open`, and `activated(index)`. Its
drop-down uses `popup`, so it is not clipped by content ancestors and closes
after selection, Escape, or an outside press.

`menu` owns keyboard-navigable `menu_item` children. Each item emits its own
`triggered()` signal and the menu closes after activation.
`tool_tip` uses the QML timing defaults (`delay == 0`, `timeout == -1`) and
supports delayed display and automatic timeout without taking focus or mouse
input. Its `show(text, timeout)` method displays immediately; positioned
helpers remain available for native Circle code. `tool_tip_attached` provides
text, delay, timeout and visibility through one shared popup per scene.
`scroll_indicator_attached` binds horizontal/vertical indicators to a Flickable.
`dialog` exposes replaceable `header`, `footer` and `content_item` references,
standard-button flags and `standard_button()`. Its default footer is a
`dialog_button_box`; role signals drive acceptance, rejection, apply, discard,
help and reset. Dialog is modeless by default and starts with no standard
buttons. `spin_box` and `double_spin_box` compose a text field and step
buttons;
`spin_box` exposes integer range, value, and step properties, while
`double_spin_box` adds floating-point values and `decimals`; `tab_bar` keeps
its `tab_button` selection synchronized. `group_box` similarly exposes a
content item, while `separator` is a non-interactive themed line.

`stack_view` is a native owned-page adaptation of QML `StackView`. Passing a
`ptr<item>` to `push()` or `replace()` transfers ownership to the view;
`pop()` transfers ownership of the removed top page back to the caller, while
`replace()` and `clear()` destroy removed pages. The first page cannot be
popped, matching QML. `current_item`, `depth`, `empty`, and `busy` are exposed
as read-only observable properties; `busy` remains false until transitions
exist. Only the top page is visible. Pages follow the view width and height,
but their root `x` and `y` remain writable for future transitions: StackView
does not apply root-page anchors and does not derive an implicit size from its
pages. The constructor is the native counterpart of QML `initialItem`. Targeted
pop and replace variants, attached status/index data, and transitions remain
future work. Navigation requested reentrantly by a synchronous property
observer is ignored until the current mutation finishes.

`scroll_indicator` implements the standalone QML `ScrollIndicator` contract as
a non-interactive themed `control`. Writable `active`, `orientation`,
`position`, `size`, and `minimum_size` drive read-only observable `horizontal`,
`vertical`, `visual_position`, and `visual_size` properties. The visual metrics
clamp malformed input and remap position when the minimum thumb size is larger
than the logical size. The control paints directly through Skia using the
window theme. `flickable.attached<scroll_indicator_attached>()` supplies
horizontal/vertical references and binds indicator size/position to the viewport
and content dimensions. Movement activates the corresponding indicator; a
runtime timer clears activity after scrolling. Referenced indicators need their
own owner (for example the item tree).

The interactive scroll_bar counterpart derives from control. Its thumb uses
the window theme's semantic foreground colors, becomes stronger while active
or pressed, and remains customizable through the window theme. It deliberately
paints no track, matching the minimal default style used by scroll_indicator.
As in the QML Basic style, `padding` (2) insets the thumb from the bar's edges,
so a bar over a framed view does not cover the frame; the Circle `thickness`
extension (6) is the thumb's own thickness, giving a 10-unit bar. A hidden bar
(`always_off`, or `as_needed` while everything fits) ignores the pointer.
When both of a `scroll_area`'s bars are shown, each stops short of the other,
leaving the corner free as desktop styles do.

### QML API compatibility and unresolved design decisions

The compatibility target is the Qt Quick Controls QML surface translated to
Circle naming conventions: lowercase type names and `snake_case` members. A
smaller implemented subset is acceptable, but an implemented member must keep
the QML name, type, default value, mutability, signal signature, and
user-versus-programmatic emission semantics. Convenience helpers may remain only
when explicitly documented as Circle extensions; they must not replace the QML
member.

The unambiguous corrections already applied are:

- `text_field::text` replaces the former `value` property;
- the former single-line `text_edit` is `text_input`, with the QML TextInput
  member names, UTF-16 positions, read-only observable state and the
  `accepted`, `editing_finished` and `text_edited` signals; `text_field`
  derives from it instead of wrapping it, and `text_edit` is now the
  multi-line QML TextEdit counterpart;
- `abstract_button::toggled()`, `spin_box::value_modified()`, and
  `double_spin_box::value_modified()` have no payload, and `toggled()` is emitted
  only for an interactive state transition;
- integer `spin_box` and floating-point `double_spin_box` are separate types,
  with their QML property types and defaults;
- activation is reported by `menu_item::triggered()`, not by an indexed signal
  on `menu`;
- `tool_tip` uses signed timing properties, QML defaults, and provides `show()`.

#### Signals that share a name with a property

C++ cannot declare two members with the same name, so a QML signal named like
a property of the same type needs a native rule. Circle applies two rules, in
this order, and only where such a collision exists; every other signal keeps
its QML name:

1. **A signal equivalent to a property change is not added.** When the QML
   signal is emitted exactly when a property changes (to a known value), the
   property's `value_changed()` already is that signal, so no separate member
   exists. The same holds for every QML `<name>Changed` notification signal: it
   is always `<name>.value_changed()`.
2. **Any other colliding signal gets the `_changed` suffix.** When the signal
   carries information the property change does not (a payload, an
   accept/ignore decision, or emission at a different moment), the property
   keeps the QML name and the signal is named `<name>_changed`. Because of
   rule 1, a `<name>_changed` member therefore always stands for the colliding
   QML signal `<name>(...)`, never for the `<name>Changed` notification.

| QML member | Circle | Rule |
|---|---|---|
| `Popup.opened` property + `opened()` | `popup::opened` and `opened.value_changed()` (true) | 1: `opened()` is emitted when `opened` becomes true; the former `popup::shown` signal was removed |
| `AbstractButton.pressed` property + `pressed()` | `pressed` and `pressed.value_changed()` (true) | 1: the read-only `pressed` only changes on interactive presses |
| `TapHandler.tapCount` + `tapCountChanged()` | `tap_handler::tap_count.value_changed()` | 1: the former `tap_count_changed` signal was removed |
| `MouseArea.pressed` property + `pressed(MouseEvent)` | `mouse_area::pressed` and `pressed_changed(mouse_event&)` | 2: the signal carries the event and its `accepted` flag |

`popup::closed` is emitted after the exit transition, while the read-only
`opened` becomes false when closing starts. The native `transition` uses typed
item-property targets and parallel numeric animations; it is reusable across
popup and ListView instances, not a state/PropertyChanges system.

The remaining differences are intentionally not frozen as API. They require the
following architectural work before the affected controls can be called
QML-compatible:

1. **Read-only reactive properties.** `property<T>` is publicly assignable, while
   QML exposes such members as `Control.hovered`, `Slider.position`,
   `ComboBox.currentText`, and visual-position values as read-only. `stack_view`,
   `scroll_indicator`, and `progress_bar` currently expose private properties
   through const observable references, which is safe but repeated.
   Add a public observable `read_only_property<T>` or property view
   with a private writer token. Do not approximate this with ordinary getter
   methods because that loses declarative observation. Afterward, move transient
   state ownership out of public writable properties; `pressed` must only appear
   on controls that define it in QML, not on every `control`.

2. **C++ type/member name collisions.** The implementation class `text_item`
   is exposed through the public `text` type alias, permitting the QML `text`
   property. `value` remains a compatibility reference to the same property.

3. **Remaining press signals.** Buttons expose release, cancellation and hold
   signals; MouseArea exposes mouse-event payloads, release, hold, double-click,
   motion, wheel and cancellation. TextField/TextArea pressed, released and
   press_and_hold payload signals remain missing.

4. **Exclusive button groups.** Replace `radio_button::group` strings with
   `abstract_button::auto_exclusive` plus a non-visual `button_group` object.
   Sibling radio buttons remain auto-exclusive by default; the group object must
   support non-siblings, `checked_button`, `exclusive`, and add/remove operations.
   Removing the string API before this object exists would discard supported
   behavior, so it remains provisional.

5. **Popup focus.** `close_policy` now covers press/release and
   outside/outside-parent variants, `dim` initially follows `modal`, and enter/exit
   transitions are available. Before replacing `take_focus`, separate requested `focus` from
   read-only active focus in the item/focus model. Popup defaults must then be
   restored exactly per type rather than inherited accidentally. `open_at()` and
   `open_below()` are Circle positioning extensions and should become protected
   implementation helpers if the native public surface is required to be strict.

6. **Dialog subcontrol ownership.** Standard-button flags, `dialog_button_box`,
   integer result codes and replaceable header/footer/content references are
   implemented. Default parts are owned by Dialog; custom replacements are
   observed, with ownership retained by their external `ptr`. The provisional
   accept/reject properties, `finished` and `no_result` were removed. Dialog's
   button box still implements a subset of the full Qt Container API.

7. **Container and replaceable subcontrols.** Add a `container` base before
   finalizing `tab_bar`; it must provide observable content/count/current-index
   state and add, insert, move, remove, take, and item-at operations. `stack_view`
   deliberately remains a separate LIFO owned-page control: sharing a base would
   force unlike navigation and child-ownership contracts together. Define
   ownership rules for replaceable object-valued members before exposing
   `combo_box::popup`, `group_box::label`, menu content/actions, or dialog
   header/footer. `tracking_ptr` is suitable for observation but does not by
   itself specify replacement ownership.

After those foundations, fill the remaining ordinary subset gaps: CheckBox
`check_state`/`tristate`/`next_check_state`;
Switch dragging plus read-only position values; Slider live/snap and visual
position; ComboBox display, edit,
highlight and model-role members; GroupBox label metrics; and TabBar position
and attached metadata. These are implementation work, not reasons to invent
alternative public names.

`password_field` and the generic `separator` have no direct Qt Quick Controls
types and are Circle extensions. `menu_item::shortcut`, positioned tooltip
helpers, and `tab_bar::activated(index)` are also provisional extensions. They
should either be backed by the corresponding QML model (`Action`, attached
ToolTip, current-index observation) or clearly moved to an extension namespace
before the compatibility surface is declared stable.

The default controls paint directly through Skia. They do not create hidden
rectangle/text subtrees except where composition adds existing behavior
(`password_field`, `spin_box`, `double_spin_box`, `group_box`, and the
overlay controls). `text_field` and `text_area` paint their background
directly and inherit their text rendering from their editors.
