---
name: circle-item-tree
description: Reference for Circle's `item` base class — the visual tree node every UI element derives from — covering tree and scene association, ownership, scene-local deferred `polish()` work, invalidation, rendering, transforms, opacity and hit-testing. Use this skill whenever you subclass `item`, add or move children, implement `draw()`/`render_content()`, schedule polish, depend on `item::scene()`/`window()`, or debug stale geometry or repaint behavior.
---

# Circle item tree

`item` (`include/circle/item.hpp`) is the base class for every visual tree node — see the class
hierarchy in [docs/architecture.md §2](../../../docs/architecture.md). Read that section for the
full property/signal tables; this skill is about the *contracts* that are easy to violate when
writing new item subclasses.

## Tree management

- `add(item_ptr child)` sets `child->parent` but does **not** take ownership — the caller must
  keep the `item_ptr` alive. `add<T>()` creates, adds, *and* stores ownership in
  `owning_items_`, returning a `tracking_ptr<T>` — prefer `add<T>()` unless you have a specific
  reason to manage the child's lifetime yourself.
- `insert(child, index)` is index-based; `insert_after(sibling, child)` is preferred whenever the
  caller knows a neighbour but not a numeric index — it tolerates not-yet-compacted null slots
  and doesn't depend on internal indexing. This is what `repeater<T>` uses to keep model order
  matching visual order without doing its own index arithmetic.
- `children()` returns non-owning `tracking_ptr`s.

Subclasses learn about tree changes only through signals — `item` deliberately does not
interpret what happened:

| Signal | Fires when |
|---|---|
| `children_changed` | a child was added, inserted, or destroyed |
| `child_geometry_changed` | a child's `x`/`y`/`width`/`height` changed |
| `child_visibility_changed` | a child's `visible` changed |

This is why layout logic lives in `positioner` (see `circle-layout`) rather than in `item`
itself: `item` has no `reposition()` and no opinion about what `visible` means to anyone.

## Scene association and invalidation

- `item::scene()` follows the parent chain to a `scene_content_item`. It is the canonical host
  association for focus, overlay, polish and invalidation.
- `item::window()` is only a convenience query for an SDL-backed scene. It returns `nullptr` for
  unattached, offscreen and externally hosted trees; core item/control behavior must use
  `scene()` instead of treating a window as proof that the item is active.
- Moving a subtree between scenes detaches scene-owned focus, hover, pointer grabs and queued
  polish from the old scene. Do not cache a scene or window pointer across reparenting.
- `focus = true` set before an item has a scene is adopted when its subtree enters one; the
  `focus` value does not change then, so an item that starts scene services on focus (like text
  editors starting text input) must also override `on_focus_adopted()`.
- `redraw()` increments the content revision and propagates visual invalidation through parents.
  At the scene root it calls `scene::request_update()`, whose clean-to-pending signal is
  coalesced for the host scheduler.

## Deferred work: `polish()`

A generic once-per-frame hook (Qt's `polish()`/`updatePolish()` equivalent). **Reach for this
instead of doing expensive or order-sensitive work synchronously from a property/signal
handler** whenever the work needs the *final* state of a subtree for the frame, not a
mid-cascade intermediate value.

- `set_polish_needed()` — arms `polish()` to run before the next render. An attached item is
  queued only in its owning scene; an unattached tree keeps the flag locally until explicit
  `polish_tree()` or later attachment.
- `polish()` — protected virtual, runs at most once per request.
- `ensure_polished()` — flush *now*, compacting the child list first (so `polish()` never sees
  null slots). `render()` and `find_mouse_target()` already call this as a safety net for items
  reached outside a normal `polish_tree()` pass. Call it explicitly only when you need geometry
  that must be correct *right now*, without waiting for a render — as tests do.
- `polish_tree()` — flushes a whole subtree **children-first**, so a child's size is published
  before a parent that derives its own size from it runs. `scene::render()` invokes it on the
  private scene root and then drains only that scene's tracked queue. For an unattached tree it
  repeats local sweeps until settled or an iteration cap gives up.

**Why deferral matters for destruction handling:** `before_destroyed` fires while the dying
child is still present and non-null in `children_` — acting immediately would mean anchoring to
(or measuring) an object that's about to disappear, and handler ordering can't be relied on
either. `set_polish_needed()` + `polish()` is the established way to react to structural changes
*after* the current cascade settles, instead of synchronously inside the notification.

If you're writing a subclass that needs to recompute something whenever children change,
subscribe to the relevant `child_*_changed` signal and call `set_polish_needed()`, then do the
actual recompute in an overridden `polish()` — don't do it inline in the handler. `positioner`
(see `circle-layout`) is the canonical example, including the `repositioning_` reentrancy guard
you'll likely also need if your `polish()` itself changes children's geometry.

## Rendering

- `render(ctx)` — applies the item's own transform and opacity, then chooses local content or a
  cached layer composition. You normally don't override this.
- `render_content(ctx)` — draws the item and its clipped children. **Override this**, not
  `render()`, when a subtree component needs custom composition (e.g. `flickable` clips/offsets
  children here) — overriding `render()` instead duplicates capture/opacity logic that
  `render()` already provides for free.
- `render_source(ctx)` — captures local content without root presentation or the root's own
  layer; used by the layer/effect-capture machinery (see `circle-effects-gpu`) to avoid capturing
  a layer into itself.
- `draw(ctx)` — the real per-item paint hook; no-op in base `item`, override this for a new
  visual leaf type.
- `invalidate()` — clears cached render state; `redraw()` bumps the content revision, emits
  `visual_changed`, and propagates to ancestors/scene. Call `redraw_on(props...)` in a
  constructor to wire "these properties changing should invalidate + redraw" without writing the
  boilerplate by hand.

### Transform

Position/scale/rotation are nested `SkCanvas` transforms, not absolute coordinates — a child
never computes its own screen position, it only ever draws in its parent's already-transformed
local space (`canvas->save()` / `apply_transform(ctx)` / draw / `canvas->restore()`). `scale`,
`rotation`, and `transform_origin` are **purely visual**: they never feed back into
`width`/`height`/`x`/`y`, so a scaled or rotated item never disturbs `anchors` or a `positioner`
computing sibling layout. Don't write code that assumes a transformed item's on-screen bounds
equal its `width`/`height` for layout purposes — they don't; only for hit-testing/painting.

### Opacity

Effective opacity is carried in `gfx::context` and multiplied per-item as rendering recurses —
this mirrors QML's *non-layered* opacity model, where overlapping siblings each apply their own
opacity rather than the whole subtree being composited into one layer first. `opacity == 0` does
**not** disable hit-testing (it still participates in `find_mouse_target()`) and, like
scale/rotation, never feeds back into geometry or anchors. `layer.enabled` changes this to group
composition (capture at full opacity, apply inherited opacity once to the finished texture) — see
`circle-effects-gpu` before assuming opacity behaves identically with and without a layer.

## Hit-testing

Hit-testing inverts the same per-item transform used for rendering rather than walking
accumulated absolute coordinates — so it stays correct under nested scale/rotation/scroll without
extra bookkeeping:

- `to_local(parent_x, parent_y)` (private) — inverse of `apply_transform()` for *this* item.
- `to_children_space(local_x, local_y)` (protected virtual, identity by default) — maps this
  item's box into the space its children's `x`/`y` live in. Override this (as `flickable` does,
  adding `content_x`/`content_y`) if your item offsets its children's visual position without
  changing their stored `x`/`y` — otherwise hit-testing and rendering will disagree.
- `map_to_local(scene_x, scene_y)` (public) — walks the `parent` chain composing the two
  primitives above; use this instead of manual arithmetic whenever you need to convert a
  scene-space point into an item's local coordinates (as `text_input` does for click→cursor
  and `scroll_bar` does for thumb dragging).
- `find_mouse_target()` — top-down recursion using the same two primitives.

If you're computing a drag/pan delta directly from raw event coordinates instead of going through
`map_to_local()`, note the known gap: `flickable`'s wheel/drag handling currently does exactly
that and is wrong under a scaled/rotated ancestor (see "Known Inconsistencies" in
architecture.md) — don't copy that pattern into new code; go through `map_to_local()`.

## Ownership pitfall to watch for

`item` has **two** child-related vectors: `owning_items_` (owns, populated by `add<T>()`) and
`children_` (non-owning `tracking_ptr`s, populated for every child regardless of how it was
added). A child added via `add(item_ptr)` does **not** land in `owning_items_` — the caller must
keep it alive. When reviewing or writing code that calls `add(existing_ptr)`, check that
something else in the same scope actually owns `existing_ptr` for as long as it needs to render.
