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
- `operator=(value)` — write value, fires `value_changing` then `value_changed` (only if value actually changed)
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
│   ├── text
│   ├── text_edit
│   ├── image
│   ├── mouse_area
│   ├── flickable
│   │   └── list_view_base
│   │       └── list_view<T>
│   ├── scroll_bar
│   ├── scroll_area
│   ├── repeater<T>
│   ├── window_content_item
│   └── positioner    — arranges children (see §4)
│       ├── row
│       └── column
├── timer
└── number_animation
```

### `item`

Core visual item. Every element in the UI tree is an `item`.

**Properties:** `x`, `y`, `width`, `height`, `visible{true}`, `enabled{true}`,
`focus`, `parent` (tracking_ptr)

**Signals:** `key_pressed(key_event&)`, `key_released(key_event&)`

**Tree management:**
- `add(item_ptr child)` — adds a child, sets `child->parent`
- `add<T>()` — creates, adds, and returns a `tracking_ptr<T>` to the new child
- `insert(child, index)` — inserts at a position in the child list
- `insert_after(sibling, child)` — inserts directly behind `sibling`, or
  appends if `sibling` is not a child. Preferred over `insert()` when the
  caller knows a neighbour but not an index — it does not depend on the
  internal indexing and tolerates not-yet-compacted null slots
- `children()` — returns list of children (non-owning `tracking_ptr`)
- Ownership is held in `owning_items_` (vector of `ptr<item>`)

**Child notifications.** `item` reports what happened to its children and
deliberately does not interpret it. Subclasses subscribe to what they need:

| Signal | Fired when |
|--------|-----------|
| `children_changed` | a child was added, inserted or destroyed |
| `child_geometry_changed` | a child's `x`, `y`, `width` or `height` changed |
| `child_visibility_changed` | a child's `visible` changed |

This is what keeps positioning out of `item`: the base class has no
`reposition()` and no idea that `visible` matters to anyone. See
`positioner`.

**Deferred work (`polish`).** A generic once-per-frame hook, equivalent to
Qt's `polish()` / `updatePolish()`:

- `set_polish_needed()` — request `polish()` to run before the next render
- `polish()` — protected virtual hook, runs at most once per request
- `ensure_polished()` — flush now; also compacts the child list, so `polish()`
  always sees a list without null slots

`render()` and `find_mouse_target()` call `ensure_polished()` automatically.
Call it explicitly only when reading geometry that must be current *right
now* — as tests do.

Deferral is what makes reacting to destruction safe: `before_destroyed` fires
while the dying child is still present and non-null in `children_`, so acting
immediately would mean anchoring to an object about to disappear. Handler
ordering cannot be relied upon either, because `tracking_ptr`'s move
constructor re-registers its nullify handler and any `children_` reallocation
re-registers all of them.

**Rendering:**
- `render(ctx)` — calls `draw(ctx)`, then recursively renders all visible children
- `draw(ctx)` — virtual, overridden by visual subclasses (no-op in base `item`)
- `invalidate()` — virtual, clears cached render state
- `redraw()` — walks up to window, calls `window::request_update()`
- `redraw_on(props...)` — convenience: connects `value_changed` → `invalidate + redraw`

**Geometry:**
- `render_x()` / `render_y()` — absolute screen coordinates, accumulated from parent chain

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

### `text`

Single-line text label.

| Property | Type | Description |
|----------|------|-------------|
| `value` | `string` | text content |
| `color` | `color` | text color |
| `font` | `font` | font settings |

Text auto-calculates its `width`/`height` from font metrics when rendered.

### `text_edit`

Minimal single-line editable text item.

| Property | Type | Description |
|----------|------|-------------|
| `value` | `string` | text content |
| `color` | `color` | text color |
| `font` | `font` | font settings |
| `cursor_position` | `size_t` | insertion cursor index |
| `read_only` | `bool` | disables editing when `true` |

**Signal:** `editing_finished` — emitted on Enter

Supports mouse focus, caret rendering, left/right/home/end navigation,
backspace/delete, and basic ASCII text entry.

### `image`

Displays a raster image from a file path. Loaded lazily on first `draw()`.

| Property | Type | Description |
|----------|------|-------------|
| `source` | `string` | file path |
| `source_width` | `unit` | loaded image width (read after load) |
| `source_height` | `unit` | loaded image height (read after load) |

### `mouse_area`

Invisible hit-testing overlay. Overlaps any item and captures mouse events.

| Property | Type | Description |
|----------|------|-------------|
| `enabled` | `bool` | whether hit testing is active |
| `contains_mouse` | `bool` | mouse is currently inside |
| `pressed` | `bool` | any button is down |
| `contains_press` | `bool` | button was pressed inside and not yet released |

**Signal:** `clicked` — emitted on button-up inside the area

---

## 4. Positioning

### `anchors`

QML-inspired declarative constraint-based layout. Each `item` owns an
`anchors` object.

Six anchor points per axis:
- Horizontal: `left`, `horizontal_center`, `right`
- Vertical: `top`, `vertical_center`, `bottom`

Rules:
- At most 2 of the 3 horizontal anchors may be set (2 = overrides width)
- At most 2 of the 3 vertical anchors may be set (2 = overrides height)
- Can only anchor to siblings or direct parent

Convenience methods:
```cpp
item->anchors.fill(parent);           // all 4 sides → parent
item->anchors.center_in(parent);      // horizontal + vertical center
item->anchors.margins = 10;           // sets all 4 margin properties
```

Anchors propagate changes reactively: when the source item moves, all
dependents are recalculated via signal chains.

### `positioner`

Base class for items that arrange their children in a fixed pattern — QML's
`Row`, `Column`, `Grid`, `Flow`. A positioner only *places* children; it does
not negotiate their sizes. That distinction matters: **layouts**
(`RowLayout` / `ColumnLayout` / `GridLayout` with `fillWidth`,
`preferredWidth`, ...) are a separate concept and are **not implemented**.

Owns the shared properties `spacing`, `padding` and the four per-side
paddings, plus the `padding` → four-sides propagation.

All positioning logic lives here, not in `item`. The constructor decides what
to react to:

```cpp
children_changed.connect(schedule);
child_visibility_changed.connect(schedule);
// a wrapping positioner (Grid/Flow) would add child_geometry_changed
```

Subclasses implement one method:

- `reposition()` — pure virtual, places the visible children. Must be
  **idempotent**: it is re-run in full on every relevant change rather than
  patched incrementally.
- `polish()` is `final` and simply calls `reposition()`.

#### Scheduling

Positioning is **always deferred** to the next polish pass — there is no
synchronous path. One uniform invariant: *children are positioned before the
next render*. Tests (and any code needing geometry immediately) call
`ensure_polished()`.

### `row` / `column`

Each is just one `reposition()` implementation over `positioner`: children
chained left-to-right (`row`) or top-to-bottom (`column`) with anchors.
Changes to `spacing` or `padding` propagate reactively through `BIND_EQ`
without any repositioning.

**Invisible children take no space.** A child with `visible == false` is
skipped entirely: it gets no anchors, and the next visible child is chained to
the previous *visible* one. This matches QML's `Row` / `Column`, and is what
makes a `repeater` usable inside a positioner — see below. Note the child's
own geometry is left untouched; hiding an item never modifies its `width`.

`children_width` / `children_height` also ignore invisible children.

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
   by `row` / `column` positioners and never consumes a spacing slot.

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

## 5. Simple Types

### `unit`

```cpp
using unit = int;
```

All coordinates, sizes, margins — integer pixels. No floating-point
coordinates exist anywhere in the layout engine.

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

### `application`

Top-level singleton. Sets global `app` pointer in constructor.

**Key responsibilities:**
- Owns the SDL event loop (`exec()`)
- Owns all windows (via raw pointer vector `windows_`)
- Owns the `animation_driver`
- Manages `continuous_render_` reference counter
- Provides `before_frame` signal (emitted each frame in continuous mode)
- Owns `font_database` (Roboto Regular loaded by default)

**Render loop modes:**

```
continuous_render_ > 0          continuous_render_ == 0
(animation active)               (idle / reactive)
─────────────────────────────   ──────────────────────────────
poll all queued events           event_wait (blocking)
before_frame()                   handle event
for each window: redraw()        poll remaining queued events
                                 for each window: render_if_dirty()
```

**API:**
- `install_animation_driver(unique_ptr<animation_driver>)` — replaces driver
- `get_animation_driver()` — returns current driver
- `request_continuous_render()` / `release_continuous_render()` — ref-counted
- `set_vsync(bool)` — applies to first window only
- `post_event(event)` / `register_event_handler(obj)`

### `window`

Wraps an SDL3 window + Skia rendering context.

**Properties:** `width`, `height`, `content_item` (ptr to `window_content_item`)

**Signal:** `frame_rendered` — emitted after every `SDL_RenderPresent`
(equivalent to Qt's `QQuickWindow::frameSwapped`)

**Internal state:** `dirty_` flag, `resized_` flag

**Private methods (framework-internal):**
- `render_if_dirty()` — renders only if dirty (reactive mode)
- `redraw()` — unconditional full scene render (continuous mode)
- `set_vsync(bool)` — forwards to `gfx::set_vsync`
- `set_focus(item*)` — manages focus transfer

---

## 7. Animation System

### `animation_driver`

Abstract base class owned by `application`. Manages a `vector<tracking_ptr<number_animation>>`.

**Subclasses:**

| Driver | Tick source | When to use |
|--------|-------------|-------------|
| `timer_driver` | SDL timer (16 ms) | default; no vsync needed |
| `vsync_driver` | `application::before_frame` | smooth animations tied to display |

`vsync_driver` calls `request_continuous_render()` / `release_continuous_render()`
and `set_vsync(true/false)` as animations are added/removed.

Both drivers measure their own delta time using `std::chrono::steady_clock`.

**Access:** `animation_driver::instance()` → `app->get_animation_driver()`

**Install:**
```cpp
app.install_animation_driver(make_vsync_driver());
```

Default driver installed in `application::application()`: `timer_driver`.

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

A set of macros in `declarative.hpp` for defining reusable self-contained
components in a QML-like style:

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

- `COMPONENT(base, name)` — declares a struct inheriting from `base` and
  `base_component<name>`

- `DECLARE(type, name)` — pre-allocates an owned child to avoid double-allocation
  when the same name is used in `CHILD`

- `BODY(name)` — declares a `static` constructor body method; inside it:
  - `root` — `tracking_ptr<component_t>` pointing to the component being constructed;
    use `root->prop` to access component properties and declared children
  - `obj` — reference to the item currently being configured (the innermost `CHILD`
    target, or the component itself at top level)
  - `anchors` — `anchors&` of the current `obj`

- `CHILD(type, name)` — adds a child of `type` to the current `obj`; if `name` was
  previously `DECLARE`d, reuses that allocation; opens a scope where `obj`, `parent`,
  and `anchors` are rebound to the new child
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
event_type::sdl    — raw SDL event (keyboard, mouse, window lifecycle)
event_type::timer  — timer fired
event_type::user   — custom user-posted event (void* data1, data2)
```

`to_circle_event()` converts SDL events to `circle::event`. Events are
dispatched to all windows and registered `object` event handlers by
`application::handle_event()`.

---

## 11. Data Flow Summary

```
[User input / SDL events]
        ↓
application::exec() — polls or waits for events
        ↓
handle_event() → window::handle_event() → item::on_event() / key_pressed signal
        ↓
property mutations → value_changed signals → bindings recalculate →
  further property mutations → item::redraw() → window::request_update() → dirty=true
        ↓
[Continuous mode]                    [Reactive mode]
before_frame() →                     (after event batch)
animation_driver::tick() →           render_if_dirty()
  advance() →                          └── redraw()
  property mutations →                      └── SDL_RenderPresent (+ vsync block)
redraw() (unconditional) →
  SDL_RenderPresent (vsync block)
```

---

## 12. Known Inconsistencies

- **`unit = int`** — integer-only coordinates. No sub-pixel rendering is
  possible. Animations interpolate `int` values, causing visible stepping
  at slow speeds.

- **`timer::running` is not writable** — unlike `number_animation::running`
  which was refactored to start/stop on assignment, `timer` still requires
  calling `start()` / `stop()` explicitly.

- **`image::source_width/source_height` semantics** — documented as "read-only"
  in comments but are plain writable `property<unit>`. No enforcement.

- **`CIRCLE_UB` is a no-op** — anchor constraint violations (e.g. setting left +
  right + horizontal_center simultaneously) are silently ignored.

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

- **`app` is a raw global pointer** — documented with FIXME. Using circle as a
  static library with dynamically loaded plugins will result in each binary
  having its own copy of `app` and `animation_driver`.

- **`insert_after()` is a linear scan** — inserting *n* children one by one
  costs O(n²) pointer comparisons. Cheap per step, but a positioner filled
  from a large model pays for it. The anchor rebuild itself is *not* affected:
  deferred polishing coalesces a batch of insertions into a single O(n)
  `reposition()` pass.

---

## 13. Missing Features

- **Float coordinates / sub-pixel rendering** — `unit = int` is fundamentally
  limiting for smooth animations and HiDPI.

- **Z-ordering** — items are rendered strictly in tree order. No way to bring
  an item to front without re-parenting.

- **Clipping / masking** — `item` has a `clip` property that clips both
  rendering and mouse event delivery to the item's bounds. Arbitrary shape
  masking (e.g. rounded-rect clip) is not supported.

- **Opacity** — no per-item alpha compositing. Only `color.a` on `rectangle`.

- **Scroll area** — no scrollable container.

- **State machine / transitions** — no declarative state/transition system.

- **HiDPI / DPI scaling** — no handling of device pixel ratio.

- **Async image loading** — images are loaded synchronously on first `draw()`,
  blocking the render thread.

- **Drag and drop** — not implemented.

- **Tooltips** — not implemented.

- **Theming / styling** — no global style system.

- **Layout sizing** — `row` / `column` do not set their own `width` / `height`
  from content; the container size must be set manually or via anchors.

- **RTL / BiDi text** — not supported.

- **Animation for non-unit types** — only `property<unit>` can be animated.
  No `color_animation`, `string animation`, etc.

- **`number_animation` with `float` target** — can only animate `unit` (int).
