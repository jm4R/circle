---
name: circle-declarative-dsl
description: Reference for Circle's QML-like declarative component macros in declarative.hpp — COMPONENT, DECLARE, BODY, CHILD, CHILDREN — used to define reusable, self-contained UI components in C++. Use this skill whenever you define a new reusable Circle component/widget, nest children declaratively inside one, bind a child property to a repeater model, or see/write code using COMPONENT(...)/BODY(...)/CHILD(...)/CHILDREN(...) macros — including debugging "use of undeclared identifier root/obj/parent/anchors" style errors inside one of these macro bodies.
---

# Circle declarative component DSL

Macros in `include/circle/declarative.hpp` for defining self-contained, QML-like components in
C++. Full macro reference: [docs/architecture.md §9](../../../docs/architecture.md#9-declarative-component-dsl).
This skill focuses on getting the scoping right — that's where mistakes happen.

## Shape of a component

```cpp
COMPONENT(rectangle, dice)
{
    BODY(dice)
    {
        obj.width = 114;
        obj.height = 114;
        obj.radius = 14;
        obj.border_color = argb(0xa0'00'00'00);

        CHILD(mouse_area, mouse)
        {
            anchors.fill(parent);
        }

        obj.gradient = BIND((mouse->contains_mouse, cm),
                             cm ? dice_gradient_hover : dice_gradient);
    }
};
```

- `COMPONENT(base, name)` declares `struct name : base` — `name` *is* the
  component type; construct it normally (`root->add<dice>()`, `make_ptr<dice>()`, ...).
- `BODY(name)` declares a `static` constructor body. **`c_body` is `static`** on purpose — there
  is no implicit `this`, so accidentally reaching for a base-class member directly is a compile
  error instead of a subtle bug. All component state goes through `root->`.
- `CHILD(type, name)` adds a child of `type` to the *current* `obj` and opens a new scope where
  `obj`/`parent`/`anchors` are rebound to that child. Nesting `CHILD` inside `CHILD` builds the
  tree exactly as it reads — see the `die`/`faceN`/`dotN` nesting in
  `examples/demo-declarative/demo_declarative.cpp` for a multi-level real example.

## Scope variables — know which one to reach for

| Name | Type | Refers to |
|---|---|---|
| `root` | `tracking_ptr<component_t>` | the component being constructed — use for `root->some_declared_child` or `root->some_property` |
| `obj` | `type&` | the item currently being configured (innermost `CHILD` target, or the component itself at top level) |
| `name` (the `CHILD`'s second arg) | `tracking_ptr<type>` | the same child, as a tracking pointer — use this to reference the child *from a sibling or from `root`'s scope*, e.g. inside a later `BIND` |
| `parent` | `tracking_ptr<ParentType>` | the enclosing item, one level up from the current `obj` |
| `anchors` | `anchors&` | `obj.anchors` — write directly, e.g. `anchors.fill(parent)` |

A common mistake: writing `obj.gradient = BIND((mouse.contains_mouse, cm), ...)` from *outside*
the `mouse` `CHILD` block. Once you leave a `CHILD` scope, refer to that child through its
`tracking_ptr` name (`mouse->contains_mouse`), not through a local `obj`/`anchors` that no longer
exists at that point — see the `dice` example above, where the `BIND` runs after the `CHILD`
block closes and correctly uses `mouse->contains_mouse`.

## `DECLARE(type, name)` — pre-allocate before `CHILD` needs it

```cpp
COMPONENT(rectangle, panel)
{
    DECLARE(image, img);   // pre-allocated, not yet added to the tree

    BODY(panel)
    {
        root->color = 0x802020;
        // ... elsewhere, when you reach the point where `img` belongs in the tree:
        CHILD(image, img)   // reuses the DECLAREd allocation instead of double-allocating
        {
            anchors.fill(parent);
        }
        // `root->img` is usable anywhere in the body, even before its CHILD block runs,
        // e.g. as a BIND dependency for a sibling declared earlier in the tree:
    }
};
```

Use `DECLARE` when a component needs to reference a child (as a `root->name` dependency in a
`BIND`, typically) from code that runs *before* that child's own `CHILD` block — without it,
`CHILD(type, name)` would silently double-allocate if `name` had already been declared elsewhere.
If nothing outside its own `CHILD` block needs to name a child, skip `DECLARE` — plain
`CHILD(type, name)` already allocates it.

A `DECLARE`d child is a public member (the macro leaves the access at `private:` afterwards),
so code outside the component can reach it, e.g. `view->sample_dialog` in `main()`. Keep
imperative setup that needs outside context (a window, its overlay or screen) there instead
of adding setup methods to the component.

## Non-item children — pointer handlers, timers

`CHILD` and `DECLARE` also accept `object`-derived types that are not items, like QML handlers
declared inside an Item:

```cpp
CHILD(button, target)
{
    CHILD(tap_handler, tap)   // constructed as tap_handler(*target), owned by target
    {
        obj.tapped += [] { /* ... */ };
    }
}
```

`item::add<T>()` constructs such an object with the item as its parent when `T(item&)` exists
(pointer handlers) and default-constructs it otherwise (`timer`); the item owns it, but it is
not in `children()`. Inside its block there is no `anchors`, and it cannot have children. A
`DECLARE`d type without a default constructor stays null until its `CHILD` block creates it,
so `root->name` is usable only from that point on.

## `CHILDREN(model, type)` — repeated children from a model

```cpp
CHILD(row, dices)
{
    CHILDREN(root->dice_model, dice)
    {
        // this block re-runs once per model entry;
        // `model` is bound to that entry's value, `index` to its position
        obj.highlighted = BIND((index, i), (root->selected_index, sel), i == sel);
    }
}
```

This creates a `repeater<T>` on the current `obj` (see `circle-layout` for how `repeater`
integrates with `row`/`column` positioning — generated items become children of the *enclosing*
`obj`, not of the repeater, so a `row`/`column` lays them out directly). Reach for `CHILDREN`
instead of a manual `repeater<T>` + `set_target()` any time children come from a `list_model<T>`
inside a declarative component body — it's the idiomatic spelling in this codebase.

## When something doesn't compile inside a `BODY`/`CHILD` block

- COMPONENT inheritance with BODY/DECLARE is supported. BODY uses its explicit
  name and defines the class's component_t alias; declared-child lookup is a
  free template helper, not a duplicated inherited CRTP member. Base bodies run
  before derived bodies. Inherited public child members and protected tags can
  be reused without duplicating allocations. If an older installed copy still
  reports ambiguous component_t, ensure the consumer uses the updated headers.

- "identifier not found" for a property/child you expect to see → check whether you're still
  inside the `CHILD` scope that declared it. Once the block closes, use the child's `tracking_ptr`
  name (`childname->prop`) instead of the bare unqualified names that only exist inside its own
  scope.
- Trying to call a base-class method with an implicit `this` inside `BODY` → won't compile,
  because `c_body` is `static`. Go through `root->` (component state) or `obj`/the relevant
  `CHILD`'s tracking pointer instead.
- A child seems to be allocated twice / your `DECLARE`d member and your `CHILD` block appear to
  produce two different objects → check that the `CHILD(type, name)` uses **the same `name`** as
  the matching `DECLARE(type, name)` — `c_get_declared_or_add` matches by that tag, not by type
  alone.
