---
name: circle-layout
description: Reference for Circle's anchors, positioners, size-negotiating row_layout/column_layout/grid_layout with attached item::layout() hints, and repeater<T>. Use whenever you position, anchor, align, stretch, space or arrange items, write a positioner/layout, debug derived geometry, or use a repeater/list model in a container.
---

# Circle layout: anchors, positioners, size negotiation, repeater

Full API/property tables: [docs/architecture.md §4](../../../docs/architecture.md#4-positioning).
This skill distinguishes positioning from size negotiation and records the
contracts a new positioner must obey.

## Mental model

- **`anchors`** is the primitive: a pairwise relationship — "keep *my* edge/point at the same
  screen position as *that* point on my parent or a sibling, plus a margin, forever, reactively."
  It knows nothing about lists of children.
- **`positioner`** (`row`, `column`, `grid`, `flow`) arranges a *list* of children by calling the same `anchors`
  API on each child automatically, whenever the child list, a child's visibility, or a child's
  geometry changes. It has no geometry system of its own — everything ultimately goes through
  `anchors`.
- **`row_layout`, `column_layout`, `grid_layout`** negotiate sizes using
  `item::layout()` hints and own visible children's geometry. These are separate
  from positioners: they clear child anchors when taking ownership. Use them
  for minimum/preferred/maximum sizes, fill, stretch, alignment and margins;
  GridLayout also consumes row/column/span metadata. See architecture.md §4 for
  defaults and the complete property tables. Do not mix anchors with
  layout-managed geometry.

If you never touch `row`/`column`, you can still position everything by hand with `anchors`
alone — that's literally all a bare QML `Item` gives you without a `Row`/`Column`/`Grid`.

## `anchors` — the pairwise primitive

Six anchor points, three per axis: `left`/`horizontal_center`/`right`,
`top`/`vertical_center`/`bottom`. `source` must be the item's **direct parent or a sibling**
(shared parent) — anchors never resolve across arbitrary tree depth, which is what keeps
`recalculate_horizontal()`/`recalculate_vertical()` a cheap one-hop lookup.

```cpp
// stretch to fit parent minus margins — BOTH horizontal anchors set →
// width becomes DERIVED, not directly assignable on that axis:
child->anchors.set_left(parent, anchors::left);
child->anchors.left_margin = 10;
child->anchors.set_right(parent, anchors::right);
child->anchors.right_margin = 10;

// chain after a sibling — only ONE horizontal anchor set → only position moves,
// width is untouched (this is exactly what row::reposition() does per child):
child2->anchors.set_left(child1, anchors::right);
child2->anchors.left_margin = 8;
```

Convenience wrappers: `anchors.fill(parent)` (all 4 → parent, both axes derived),
`anchors.center_in(parent)` (both centers → parent), `anchors.margins = 10` (all 4 margins at
once).

**The rule, and why:** at most 2 of the 3 anchors on an axis may be set. 0 or 1 set → the anchor
only *positions* the item. Exactly 2 set → the axis is deliberately over-constrained: position
*and* size are both derived, and `width`/`height` can no longer be assigned directly on that
axis. Setting all 3 is a contract violation — currently a silent no-op (`CIRCLE_UB`, see Known
Inconsistencies in architecture.md), so don't rely on it being caught; get the anchor count right
by construction.

Anchors propagate synchronously through `horizontal_changed()`/`vertical_changed()` — moving the
source recalculates every anchored item transitively, with no polish pass involved, so geometry
is current the instant you assign an anchor's source, before any render happens.

## `positioner` — arranging a list via anchors

Subclasses implement exactly one method, which **must be idempotent** (recompute from the
current `children()` from scratch every time, never a delta from the last call — the child list
may have changed shape entirely between calls):

```cpp
virtual void reposition() = 0;
```

`row::reposition()` (annotated; `column` is the same, transposed to the vertical axis):

```cpp
void row::reposition()
{
    item_ptr before{};
    for (auto& child : children())
    {
        if (!child || !child->visible) continue;      // invisible children take no space

        class anchors& anch = child->anchors;
        if (before) {
            anch.set_left(before, anchors::right);     // chain to previous VISIBLE child
            anch.left_margin = BIND_EQ(spacing);        // live binding, not a one-shot copy
        } else {
            anch.set_left(tracking_from(this), anchors::left);
            anch.left_margin = BIND_EQ(left_padding);
        }
        anch.set_top(tracking_from(this), anchors::top);
        anch.top_margin = BIND_EQ(top_padding);
        before = child;
    }
}
```

Each child keeps its own `width` — `row`/`column` never set it. This matters: a positioner never
*resizes* a child to make it fit. Circle's separate `row_layout`, `column_layout`
and `grid_layout` do that through attached `fill_width`, `preferred_width` and
stretch-factor hints; do not expect positioners to consume those hints.

**Invisible children take no space**: skipped entirely by the loop, get no anchors from the
positioner, and the next visible child chains to the previous *visible* one. `children_width`/
`children_height` also ignore invisible children. This is what makes a `repeater` (which is
itself always invisible — see below) transparent to `row`/`column` layout.

### Scheduling contract

`reposition()` runs **once, in full, before the next render**, whenever the child list, a
child's visibility, or a child's geometry changes — never incrementally, never synchronously:

```cpp
children_changed.connect(schedule);         // schedule == set_polish_needed()
child_visibility_changed.connect(schedule);  // → reposition() runs from the next
child_geometry_changed.connect(schedule);    //   polish_tree() pass (see circle-item-tree)
```

Tests (or any code needing geometry immediately) call `ensure_polished()` to force a pending
`reposition()` to run now.

Two guards protect this from itself — **carry both over if you write a new positioner**:

- **Reentrancy guard.** `reposition()`'s own anchor calls move children, which fires
  `child_geometry_changed` right back at the positioner. Run `reposition()` behind a
  `repositioning_ = true` guard (see `positioner::polish()`) so that self-triggered signal is
  suppressed — without it, every pass immediately arms another one and the scene never settles.
- **`implicit_width`/`implicit_height` assignment stays *outside* that guard**, on purpose:
  growing changes the positioner's own size, and a sibling anchored to it legitimately needs
  another pass because of that — this one case is meant to reschedule.

### Deferred sizing

`positioner` measures itself in `polish()`, *copying*
`children_width`/`children_height` into `implicit_width`/`implicit_height` rather than binding
reactively. Don't "simplify" this into a `BIND_EQ(children_width)` — `children_width` recalculates
synchronously, including from `before_destroyed` mid-removal, so a reactive binding would push
that size change straight back through the anchor graph mid-destruction and can close an infinite
cycle (parent size ← children rect ← child position ← parent size). Copying once per polish pass,
after `cleanup_children()`, breaks that at the frame boundary instead — this is a deliberate
design decision, not an oversight to "fix".

### Writing a new positioner (Grid, Flow, ...) — checklist

- Iterate `children()`, skip `!child || !child->visible`; never touch an invisible child's own
  geometry.
- Anchor each visible child via `child->anchors.set_*`, targeting `tracking_from(this)` or a
  previously-placed sibling — only one anchor per axis per child unless you deliberately also
  want to drive that child's size (most positioners shouldn't — sizing children is a layout's
  job, handled by the separate layout classes).
- Recompute from scratch every call — don't diff against the previous layout.
- **Don't call `set_polish_needed()` yourself from inside `reposition()`** — the base class
  already reschedules on every input that should trigger a new layout; inside the guarded
  section it's a no-op, outside it risks reintroducing the redundant-pass problem the guard
  exists to prevent.
- Don't read your own `implicit_width`/`implicit_height` inside `reposition()` expecting the new
  value — `positioner::polish()` assigns them only *after* `reposition()` returns.
- Reuse `spacing`/`padding`/`*_padding` where they make sense for API consistency with
  `row`/`column`, though nothing requires it.

`row.cpp` is the shortest complete reference implementation to copy from.

## `repeater<T>`

Instantiates one item per entry of a `list_model<T>`, staying in sync via `rows_inserted`,
`rows_removed`, `data_changed`, `model_reset`. Usually created through the `CHILDREN` macro (see
`circle-declarative-dsl`). Two points that matter if you're placing one manually:

1. **Generated items become children of the repeater's *target* (its own parent via
   `set_target()`), not of the repeater itself.** This is what lets a `repeater` sit inside a
   `row`/`column` and have generated items participate in positioning. `set_target()` is
   mandatory and asserted — a repeater with no target would generate items that never render,
   since the repeater itself is invisible.
2. **The repeater is always `visible == false`.** It stays in the parent's child list (so it's
   still visible in the item hierarchy for inspection) but `row`/`column` skip it and it never
   consumes a spacing slot — that's the "invisible children take no space" rule above, applied to
   the repeater itself.

Insertion is sibling-relative (`target_->insert_after(prev, item)`), not index-based, so model
order matches visual order regardless of what else the target holds — the repeater never has to
know or reason about the target's other children.
