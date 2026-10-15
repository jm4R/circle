---
name: circle-reactive-core
description: Reference for Circle's property<T>, ptr<T>/tracking_ptr<T>, signals, BIND/BIND_EQ, numeric and grouped animations, typed PropertyAction, Behavior and timers. Use whenever writing or reviewing reactive properties, bindings, ownership, signals or animation playback in this repository.
---

# Circle reactive core

Circle's object/UI layer (`item`, `rectangle`, controls, ...) is built entirely on primitives
from the external `reactive-cpp` dependency. Getting these right is the foundation for
everything else in this codebase — most bugs in new Circle code come from misusing ownership
or binding semantics, not from the UI logic itself. Full authoritative reference:
[docs/architecture.md §1](../../../docs/architecture.md) ("Reactive System").

## `property<T>`

An observable value container.

```cpp
property<int> x{42};
x.value_changed().connect([](auto& p) { std::cout << *p; });
x = 100; // fires value_changing then value_changed (only if the value actually changed)
```

- Read with `*p` or implicit `operator const T&()`.
- Write with `operator=(value)`. A no-op assignment (same value) fires nothing — rely on this
  instead of manually diffing before writing.
- `assign(value_provider_ptr<T>)` binds the property to a computed expression (this is what
  `BIND`/`BIND_EQ` produce under the hood). `detach()` breaks the binding and reverts to a plain
  stored value — do this before assigning a plain value to a bound property if you want the
  intent to read explicitly, though a plain `operator=` also removes the binding.
- Signals available: `value_changed`, `value_changing`, `before_destroyed`, `moved`.
- **Never reorder `value_changing`/`value_changed`.** `value_changing` runs first and is what
  lets *other bindings* pick up the new value (glitch-avoidance propagation); `value_changed` is
  the observer-notification phase that runs after propagation settled. Moving `value_changing`
  later breaks the two-phase contract that keeps dependent bindings consistent within one write.
- Properties are copyable today (copies the current value, not the binding); non-copyable
  behavior is opt-in via `CIRCLE_PROPERTY_NONCOPYABLE` and not the current default — don't
  assume move-only semantics unless that macro is defined in the build you're targeting.

## `BIND(...)` / `BIND_EQ(...)`

`BIND(...)` builds a `value_provider` that recomputes whenever any listed dependency property
changes, and assigns it via `property::assign`. The last argument is the expression; everything
before it lists dependencies.

```cpp
// dependency aliased to a name used in the expression:
r->radius = BIND((r->height, h), h / 3);

// multiple dependencies, mixed aliased/bare:
halo->corner_radius = BIND((panel->radius, r), (halo->glow_radius, g), r + g);

// a bare (non-tuple) dependency is auto-aliased to itself — usable directly by name:
shadow->radius = BIND(panel->radius, panel->radius * 2);
```

`BIND_EQ(x)` is exactly `BIND((x, n), n)` — "keep this property reactively equal to `x`". Use it
for straight pass-through bindings (`shadow->radius = BIND_EQ(panel->radius);`,
`anch.left_margin = BIND_EQ(spacing);`) instead of spelling out the full `BIND` form; it reads as
intent ("mirror this value") rather than "compute this expression".

A binding assigned this way keeps recalculating for the property's lifetime until something
else overwrites or `detach()`s it. There is **no binding-loop detection** — see the "Known
Inconsistencies" section of architecture.md if you're touching code with a risk of cyclic
bindings (e.g. a parent size bound to something derived from a child anchored to that parent).

## `ptr<T>` / `tracking_ptr<T>` — ownership without reference counting

A two-pointer model analogous to `shared_ptr`/`weak_ptr`, but invalidation is **signal-based**,
not refcounted:

| Type | Owns | On owner destroy | Use for |
|---|---|---|---|
| `ptr<T>` | yes | — | the one owning handle (parent holding a child, a caller holding a component it created) |
| `tracking_ptr<T>` | no | auto-nullifies | any other reference — "I want to know about this object but I don't own it" |

```cpp
ptr<item> owned = make_ptr<item>();
tracking_ptr<item> ref = owned;   // does not extend lifetime
owned = nullptr;                   // fires before_destroyed
assert(!ref);                      // ref nulled itself
```

- Default to `tracking_ptr<T>` for anything that isn't the single owner. Storing a second
  `ptr<T>` to the same object creates two owners with no coordination — that's almost always a
  bug in this codebase, not an optimization.
- `enable_tracking_from_this<T>` gives an object a `tracking_from_this()` to obtain a
  `tracking_ptr` to itself without an outstanding `ptr<T>` — `object` (and therefore every
  Circle type) already derives from this, so any `item`/`control`/etc. can call
  `tracking_from_this()` on itself.
- `before_destroyed` fires **while the dying object is still present and non-null** in whatever
  container holds it (e.g. a parent's `children_`). Never assume the object is gone the instant
  the signal fires — see `circle-item-tree` for why this matters for anything reacting to a
  child's destruction (it's why `item::polish()` exists as a deferred hook instead of acting
  immediately).
- Handler ordering across multiple `before_destroyed` subscribers is not guaranteed in general
  (a `tracking_ptr`'s move constructor re-registers its nullify handler, and any owning
  container's reallocation re-registers all of its handlers). Anything relying on a *particular*
  order needs to connect first, deliberately, in a constructor — as `anchors::item_` does.

## `signal<Args...>`

Observer pattern used throughout instead of virtual hooks for anything a subclass might not
care about.

```cpp
connection c = obj->clicked.connect([] { ... }); // RAII: disconnects when `c` is destroyed
obj->clicked += [] { ... };                       // fire-and-forget, no handle to manage
```

Prefer `connect()` (keep the `connection`) whenever the *subscriber* might outlive or care about
unsubscribing before the *signal owner* is destroyed — otherwise `+=` is fine and is what most
one-off UI wiring in this codebase uses.

## Animating properties

`number_animation` interpolates a `property<unit>` over time via an easing curve; it does not
know which driver is running it.

```cpp
auto anim = make_ptr<number_animation>();
anim->to = 300;
anim->duration = 250;          // ms, default 250
anim->easing = easing::in_out_cubic;
anim->running = true;          // writable: assigning true/false starts/stops it directly
```

`running` is the writable control surface (`start()`/`stop()` are just convenience wrappers
around it) — prefer assigning `running` when the code already treats other Circle state
reactively. `timer::running`, by contrast, is **not** writable (see Known Inconsistencies in
architecture.md) — use `timer::start()`/`stop()` explicitly for timers, don't assume the two
types are symmetric.

The active `animation_driver` (`animation_driver::instance()`) decides *when* ticks happen. The
default is `manual_animation_driver`, advanced by `runtime::advance(delta)` in native and foreign
host loops. `timer_driver` is an optional fixed-period runtime timer, while `vsync_driver` ties
into `application::before_frame`. Install an alternative on the owning runtime before animations
depend on it:

```cpp
app.install_animation_driver(make_vsync_driver());
```

For animating a property *in response to ordinary value changes* rather than manually building
and starting a `number_animation` each time, use `object::behavior_on(property, ptr<number_animation>)`
— see [docs/behavior.md](../../../docs/behavior.md) for the full contract (only one controller
per property, only `property<unit>`, ordinary assignment breaks the binding but keeps the
behavior attached, `enabled=false` settles at the last requested target). Reach for `behavior_on`
instead of hand-rolling "animate whenever this property is assigned" logic — that pattern is
already solved and has non-obvious lifetime/interception rules that are easy to get wrong from
scratch.

## Quick checklist before writing new reactive code

For ordered/parallel playback use owned `sequential_animation` and
`parallel_animation` groups with `append(ptr<animation>)` or `add<T>()`.
Groups can nest and share one top-level runtime clock; their children cannot
be started independently. Use `property_action<T>` for immediate arbitrary-value
assignments, not duration-zero numeric interpolation. Numeric `from` is NaN when
unset, so an explicit zero start is distinguishable. Full ownership, loops,
cancellation and Qt Animator differences are in
[docs/animations.md](../../../docs/animations.md). Behavior still accepts an
owned number_animation, not arbitrary groups/actions.

- Storing a reference to something you don't own? `tracking_ptr<T>`, not `ptr<T>` or a raw
  pointer.
- Deriving one property from another reactively? `BIND`/`BIND_EQ`, not a manual
  `value_changed.connect` that re-assigns the target — the macro form is what the rest of the
  codebase expects and keeps the dependency list declarative and inspectable.
- Reacting to a child/target being destroyed? Don't act synchronously inside a
  `before_destroyed` handler if the action could touch other still-connecting handlers or assume
  the object is fully gone — see `set_polish_needed()` in `circle-item-tree` for the established
  deferred-work pattern this codebase uses instead.
- Want a property to move over time? Reach for `behavior_on` before hand-building a
  `number_animation` + manual start/stop, unless you specifically need one-shot, non-reactive
  control over `from`/`to`/`running`.
