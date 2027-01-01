# Using Circle

Circle is a retained-mode C++ UI library with reactive properties, Skia rendering
and SDL3 windows. Its API is inspired by Qt Quick/QML, but applications are native
C++: there is no QML engine. For detailed comparisons, see the
[QML guide](qml-guide.md). Library implementation details belong in
[Architecture](architecture.md); unsupported features and planned work belong in
[Roadmap](roadmap.md).

## Contents

- [Build and install](#build-and-install)
- [Imperative application](#first-application-imperative-api)
- [Properties and signals](#properties-bindings-and-signals)
- [Ownership](#ownership-and-the-visual-tree)
- [Geometry and layout](#item-geometry-and-layout)
- [Declarative DSL](#declarative-dsl)
- [Component catalogue](#component-catalogue)
- [Input](#input-and-interactions)
- [Controls and themes](#controls-themes-and-overlays)
- [Accessibility](#accessibility)
- [Background work](#background-work)
- [Timing, animation and Behavior](#timing-and-animation)
- [Layers, effects and shaders](#layers-effects-and-shaders)
- [Windows](#windows-and-platform-behavior)
- [Plugins](#plugins-in-shared-libraries)
- [Examples](#examples-and-further-reading)

## Build and install

A C++20-capable compiler and CMake 3.21 or newer are required by the current
dependency set. Build Skia once, then configure Circle:

```sh
./scripts/build_skia.sh
cmake --preset debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

SDL3 and reactive-cpp are fetched automatically. See the
[repository build instructions](../README.md#building-and-installing) for release,
WebAssembly and installation variants. A consuming project uses the installed
package, not private Skia or SDL headers:

```cmake
find_package(circle CONFIG REQUIRED)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE circle::core)
```

Use `CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy` for native headless runs.
`CIRCLE_RENDERER=auto` tries OpenGL and falls back to raster; `opengl` requires
OpenGL. Inspect `window::renderer_name()` and `hardware_accelerated()` rather
than assuming OpenGL implies a physical GPU. The fallback is reported through the
[diagnostics handler](../include/circle/diagnostics.hpp); otherwise Circle writes nothing
to the console.

## First application: imperative API

```cpp
#include <circle/application.hpp>
#include <circle/mouse_area.hpp>
#include <circle/rectangle.hpp>
#include <circle/text.hpp>
#include <circle/window.hpp>

int main()
{
    circle::application app;
    circle::window view{640, 480};

    auto panel = view.content_item()->add<circle::rectangle>();
    panel->anchors.fill(view.content_item());
    panel->color = 0x243040;

    auto caption = panel->add<circle::text>();
    caption->text = "Hello, Circle";
    caption->color = circle::white;
    caption->anchors.center_in(panel);

    auto mouse = panel->add<circle::mouse_area>();
    mouse->anchors.fill(panel);
    mouse->clicked += [caption]() mutable { caption->text = "Clicked"; };

    view.show();
    return app.exec();
}
```

Create the application before its windows and UI objects, and destroy them before
the application. Objects, properties and rendering are owner-thread operations.
Do not mutate a scene from a worker thread.

`application` supplies the event loop and timing services. `window` supplies a
scene, normal `content_item()`, and an `overlay()` drawn above it. Most programs
need only these two host objects. For CPU/offscreen output or a host-owned event
loop, use the [external integration guide](external-framework-integration.md).

## Properties, bindings and signals

Include `<circle/reactive/property.hpp>` for `property`, `readonly_property`,
`property_view` and `property_ref`. Include `<circle/reactive/bind.hpp>` for
`BIND` and `BIND_EQ`.

`property<T>` stores an observable value. Read it with `*property` or its value
conversion. `BIND` generates a captureless lambda. List each dependency before
the expression and use a local name such as `h` for a member expression.

```cpp
panel->radius = BIND((panel->height, h), h / 3);
caption->visible = BIND((panel->width, w), w >= 120);
caption->opacity = BIND_EQ(panel->opacity);
```

`BIND_EQ(source)` follows one source. Bind to individual font members such as
`font.pixel_size`. Copying a property copies only its visible value.

Use `make_binding` for extra state. It stores the callable by value and accepts
move-only lambdas. In this example, a width change recomputes the radius using
the original copy of `offset`.

```cpp
unit offset = 2;
panel->radius = make_binding(
    [offset](unit w) { return w / 3 + offset; }, panel->width);
```

Only explicitly listed dependencies trigger updates. To observe changes to
`offset`, make it a property and list it alongside the width. If you capture
a reference, a raw pointer or `this`, keep the referenced object alive for
the lifetime of the binding.

Use `has_provider()` to check for any installed value provider. How you update
a bound property determines whether it continues to follow its source.

| Operation | Effect on the binding |
| --- | --- |
| `width = 100` | Removes the binding even if the width is already 100. |
| `width.set_current_value(100)` | Keeps the binding. The next update from the source can change the width again. |
| `width.detach()` | Removes the provider and keeps the current width. |
| `width = BIND_EQ(other)` | Replaces the binding and follows `other`. |

Signals use `connect(callback)` or `+= callback`. A plain `connection` does
not disconnect when its local handle goes out of scope. Call `disconnect()`
explicitly, or retain a `scoped_connection` to disconnect automatically:

```cpp
circle::scoped_connection observation =
    panel->width.value_changed().connect([](auto& value) {
        // Read the updated width with *value.
    });
```

Keep callback captures valid for the entire subscription lifetime. Property
notification is synchronous; avoid circular bindings. When a handler changes a
property, it can immediately trigger other handlers. A cycle only terminates if
its values stop changing (two `BIND_EQ` mirrors do). A binding that keeps
updating itself, as in `a = b + 1` with `b = a + 1`, would recurse until the
stack overflows.

In builds without `NDEBUG`, Circle stops such a binding after ten nested
updates and reports a binding loop with the file and line of the binding
through the [diagnostics handler](#anchors). Both bindings stay installed and
the properties keep the last computed values. QML reports a loop on the first
nested update, even when it would settle. Loops made only of handlers, without
a binding, are not detected.

Release builds skip the check. Configure Circle with
`-DREACTIVE_CPP_BINDING_LOOP_CHECK=ON` to keep it there, or with `OFF` to
disable it everywhere. Applications that link `circle::core` get the same
setting, also from an installed package.

### Read-only observable state

`readonly_property<T, Owner>` stores derived state in one member. Only
`Owner` can call its `set()` method. Read it with `get()`, `*value`, `value->member`
or conversion to `const T&`. Use it directly in `BIND`/`BIND_EQ` and observe its
`value_changing()`, `value_changed()` and `before_destroyed()` notifications.
Callback arguments are read-only views, so a notification does not expose the
writer. `connect(callback, arguments...)` invokes the callback once immediately
and then on changes; `|=` has the same immediate-subscription convenience.

```cpp
class model : public circle::object {
public:
    circle::readonly_property<int, model> count{0};
    void append() { count.set(*count + 1); }
};

model rows;
circle::property<int> doubled{BIND((rows.count, value), value * 2)};
```

For a function that observes properties from different owners, take
`property_view<T>` by value. For example, a button and a text field declare
`hovered` in different base classes, but both can use the same function.

```cpp
circle::connection observe_hover(circle::property_view<bool> hovered,
                                 void (*on_hover)(bool))
{
    return hovered.connect([on_hover](const auto& value) { on_hover(*value); });
}
```

A view borrows its source. For direct reads, keep the source alive at the same
address. Subscriptions and bindings can outlive the view. Bindings follow a
moved writer and detach when it is destroyed. Keep the returned connection
for explicit disconnection or use `scoped_connection` for automatic cleanup.

Read-only properties include editor selection, loader and shader status, image
dimensions, list count and control hover. Button and MouseArea expose
`pressed` as read-only. Slider and ScrollBar expose a writable `pressed`,
matching their Qt Quick Controls contract.

## Ownership and the visual tree

`ptr<T>` is an owning handle created by `make_ptr<T>()`.
Use `trackable<T>` for a local item or a member stored inline. It keeps the
item at a stable address and cannot be copied or moved. Both owners notify
observers before destruction. A `tracking_ptr<T>` observes either owner and
becomes null when the object is destroyed.

Create visual items through one of these owners or through `add<T>()`.
A bare local such as `rectangle child;` skips public `before_destroyed`
notifications and can leave the parent's geometry out of date.

```cpp
auto panel = circle::make_ptr<circle::item>();
{
    circle::trackable<circle::rectangle> child;
    child->width = 120;
    panel->add(child);
} // The child is destroyed and the panel updates its bounds.
```

`parent->add<T>()` creates and owns a child and returns a tracking
pointer. `parent->add(existing_tracking_pointer)` only attaches an externally
owned object. Keep its `ptr` or `trackable` alive. Do not assume attaching any reference
transfers ownership.

```cpp
auto owned = circle::make_ptr<circle::rectangle>();
panel->add(owned);                  // the local ptr still owns it
owned->width = 120;
auto tracked = circle::tracking_ptr<circle::rectangle>{owned};
owned = nullptr;                   // destroys and detaches it; tracked becomes null
```

Use `child->parent()` to read the visual parent. An unattached item has a
null parent. To move a child, call `add(child)` on its new parent. Use
`insert(child, index)` or `insert_after(sibling, child)` to choose its
position. Reparenting transfers ownership if the old parent owned the child
through `add<T>()`. External owners and components that created a part with
`add_internal<T>()` retain ownership.

```cpp
auto left = circle::make_ptr<circle::item>();
auto right = circle::make_ptr<circle::item>();
auto child = left->add<circle::rectangle>();
child->width = BIND_EQ(child->parent()->width);

right->add(child);
child->width = BIND_EQ(child->parent()->width); // Follow the new parent.
```

A binding selects its dependencies when installed. Moving the child does
not redirect a binding to the new parent's width. Reinstall it as shown
above if it should follow the new parent.

`children()` returns a const reference to the list of tracking pointers.
You can modify a child through a valid pointer. During destruction the list
can temporarily contain null entries. Use the tree operations above to
change membership.

The following getters return const references to handles. They allow access
to the object without copying the handle or allowing callers to replace it.

| Getter | Return type |
| --- | --- |
| `item::parent()`, `pointer_handler::parent()` | `const item_ptr&` |
| `scene::content_item()`, `scene::overlay()` | `const ptr<scene_content_item>&` |
| `pane::content_item()` | `const item_ptr&` |

Keep a reference only while the object exposing it is alive. Copy an
`item_ptr` to keep tracking the original object independently. A dialog's
`content_item` remains a writable property. In a declarative `CHILD` block,
`parent` remains a local tracking pointer.

`add<T>()` also owns non-visual `object` subclasses such as timers and pointer
handlers. They are not visual children. Object-specific references such as an
effect source, transition, attached indicator or custom dialog part are normally
observations, not ownership transfers; retain their owners.

### Owning children in a custom item

Use the protected `add_internal<T>(args...)` for a permanent visual part
of your component. Store the returned `tracking_ptr<T>` if you need to
access it later. The part appears in `children()` just like an ordinary
child. Its lifetime stays tied to the component even when another item
becomes its visual parent.

Use `add<T>()` for ordinary children whose ownership should follow their
visual parent. Both methods store the owner in the `item` base.

```cpp
class status_panel : public circle::item
{
public:
    status_panel() : indicator_{add_internal<circle::rectangle>()}
    {
        indicator_->width = 12;
        indicator_->height = 12;
    }

    void show_indicator(bool show) { indicator_->visible = show; }

private:
    circle::tracking_ptr<circle::rectangle> indicator_;
};
```

If construction throws after the child has been added, the `item` base
invalidates handles to the parent before destroying its children. A child
owned by a `ptr<T>` or `trackable<T>` member of the derived class would be
destroyed earlier and could trigger callbacks on a partially destroyed parent.
Calling `add(existing_child)` alone leaves that ownership unchanged.

If the child must be replaced or returned to the caller, plan its lifetime
separately. Check which callbacks can run when construction fails. Avoid
capturing a raw `this` in child callbacks that can outlive the derived class.
Use a `scoped_connection` member to disconnect callbacks before the fields
they use are destroyed.

## Item geometry and layout

All dimensions and coordinates use `unit` (float) in logical pixels. Device
pixel ratio affects rasterization, not layout or input coordinates.
Every `item` provides `x`, `y`, `width`, `height`, `implicit_width`,
`implicit_height`, `visible`, `enabled`, `opacity`, `scale`, `rotation`,
`transform_origin`, `focus`, read-only `active_focus`, `parent()` and `anchors`.

Initially width/height follow implicit sizes. Explicit assignment replaces that
fallback. Text and images publish natural dimensions; containers derive their
implicit size from children. Deferred layout and image decoding settle before
rendering. Use `polish_tree()` when a test or synchronous geometry read needs
the final result without rendering.

Scale, rotation and opacity are presentation-only: they do not resize layout
cells. Opacity zero does not disable input; invisible items do not receive it.

`visible` and `enabled` include the ancestors: hiding or disabling a group makes
the property false in its whole subtree, with notifications, so a binding in a
child reacts to it, for example to pause work on a hidden page:

```cpp
clock->running = BIND_EQ(page->visible);
```

A value you assign to a child meanwhile, directly or through a binding, takes
effect when the group is shown or enabled again. A popup does not follow its
parent, and the content of a closed popup is not visible. An item whose `visible`
or `enabled` you intercept yourself keeps its own value, which is reported
through the diagnostics handler.

Positioners, layouts and `children_width`/`children_height` skip only the
children hidden themselves, so a container inside a hidden group keeps its size. Opacity, a
clipped or scrolled-away position and a hidden window do not change `visible`.
Hiding an item takes the active focus from it and its children; showing it again
returns the focus unless another item took it.

`cursor_shape` selects the mouse cursor over an item. In a type derived from `item`
write the namespace, because the property hides the type:

```cpp
link->cursor_shape = circle::cursor_shape::pointing_hand_cursor;
```

`map_to_scene()` and `map_to_local()` account for ancestor transforms and
scroll offsets.

### Anchors

Anchor an item only to its direct parent or siblings. Use at most two anchors
per axis: one sets position, two derive position and size. An edge paired with
the center line on the same axis gives twice the distance between them. Do not
assign the same geometry independently. When reparenting makes a target neither
the parent nor a sibling, the item keeps its geometry until the target is valid
again.

```cpp
caption->anchors.center_in(panel);
panel->anchors.fill(view.content_item());
panel->anchors.margins = 12;

auto next = view.content_item()->add<circle::rectangle>();
next->anchors.set_left(panel, circle::anchors::right);
next->anchors.left_margin = 8;
```

Available points are left/horizontal_center/right and
top/vertical_center/bottom/baseline. `horizontal_center_offset` and
`vertical_center_offset` shift a centered item.

`item::baseline_offset` is the distance from the top of an item to the baseline of
the first line of its text. Text, editors and controls with a label maintain it;
assign it on your own items. A baseline anchor lines up texts of different sizes and
cannot be combined with another vertical anchor:

```cpp
unit->anchors.set_left(number, circle::anchors::right);
unit->anchors.set_baseline(number, circle::anchors::baseline);
```

Center lines sit at a whole-pixel offset: half of the width or height is
rounded, so a centered item lands on whole pixels even in an odd-sized parent.
Set `anchors.align_when_centered = false` on an item to keep its exact half
size; popups default to that, as Qt's popup positioner does.
Per-side margins refine placement. Anchors propagate
synchronously; container repositioning is deferred. A size derived from two
anchors is not clamped: margins larger than the target give a negative width or
height, and items anchored to that edge follow it.

Invalid requests (a null or non-parent/non-sibling target, the item itself, or
a third anchor on one axis) are ignored and reported through the diagnostics
handler, as Qt Quick prints warnings:

```cpp
#include <circle/diagnostics.hpp>

auto previous = circle::set_diagnostic_handler(
    [](const circle::diagnostic& d) { my_log(d.message); });
```

The default handler prints `circle: <message>` to stderr; pass an empty handler
to restore it.

### Positioners and size-negotiating layouts

Row, Grid and Flow accept `layout_direction = positioner::right_to_left`, which
places children from the right edge (Grid cells and Flow lines are mirrored);
Column has no horizontal direction.

| Container | Use |
| --- | --- |
| `row`, `column` | Arrange children at their own sizes; spacing and padding. |
| `grid` | Arrange own-sized children in cells; rows/columns, flow and per-axis spacing. |
| `flow` | Wrap own-sized children at a constrained width or height. |
| `row_layout`, `column_layout` | Negotiate child sizes using attached hints. |
| `stack_layout` | Show the page at `current_index`. All pages contribute to implicit size. The selected page fills both axes within its minimum and maximum constraints. |
| `grid_layout` | Negotiate a grid, including automatic/explicit cells and spans. |

Positioners skip invisible children and children with zero width or height;
excluded children retain their coordinates and their subtrees are not painted.
A child of negative size (for example `parent.width - 10` in a collapsed parent)
still takes part: it gets a position and moves the following children back by
its size.
Implicit dimensions include participating sizes, spacing and padding, without
Row/Column cross-axis offsets. Per-side padding follows `padding` until assigned
or bound separately; later changes of `padding` preserve that override.
Grid defaults to four columns when neither dimension is specified; its cells
use column/row maxima.
Flow wraps left-to-right by width or top-to-bottom by height. Assigning or
binding the relevant dimension constrains wrapping even if its value matches
the current implicit size.

`item::layout()` lazily provides minimum/preferred/maximum sizes, fill flags,
alignment, common/per-side margins, stretch factors, row/column and spans.
In `row_layout` and in the rows of `grid_layout`, `align_baseline` puts the text of
such items on one line and makes the row high enough for them. An item spanning
several rows is centered instead. As in Qt, `fill_height` leaves such an item at its
minimum height.
Linear layouts and GridLayout tracks shrink from preferred sizes toward minima
independently of stretch factors. Growth transitions from preferred-size proportions toward positive
stretch ratios, respecting maxima. Zero factors use the default proportions
when no positive factor exists. After all children reach their maxima, cells
still consume the available space and align the bounded children within them.
A grid track combines the maxima of its items; a smaller cap on one item does
not constrain a larger item in the same track. An unbounded filling item keeps
the track unbounded. Logical left/right alignment follows RTL while per-side
margins retain their physical sides. Right to left mirrors the cells around the
layout's own size, so children of a layout narrower than its minimum overflow
on the left. A layout whose own width or height is negative (for example
`parent.width - 24` inside a collapsed, zero-width parent) does not arrange its
children at all: they keep their previous geometry, while the layout still
updates its implicit size.
GridLayout omits empty tracks and consecutive tracks covered by the same items.
Logical row/column hints stay unchanged when tracks collapse after hiding an
item. Spanning items negotiate their minimum, preferred and maximum extents
across the remaining tracks.
Negative size hints select defaults: zero minimum and unbounded maximum for
ordinary items, content-derived minimum/maximum for nested layouts, and implicit
preferred size. Explicit minimum/maximum hints override the derived layout
bounds; resetting a hint to a negative value restores them. When an explicit
minimum exceeds an explicit maximum, the maximum wins, and the preferred size
is clamped between them. An explicit preferred or maximum size also caps a
derived minimum: a nested layout given a preferred width narrower than its
content keeps that width and its children overflow it. A negative side margin inherits the common margin.
Row/column default to -1 (automatic placement), spans to one. GridLayout places
children in order from a position that only moves forward: automatic cells
continue after the previous child and never fill a hole left behind, while an
explicit row or column moves that position. An unset component of an explicit
cell is 0, and a row or column beyond `rows`/`columns` is ignored.

```cpp
auto layout = view.content_item()->add<circle::row_layout>();
layout->anchors.fill(view.content_item());
auto field = layout->add<circle::text_field>();
field->layout().fill_width = true;
field->layout().minimum_width = 120;
```

Layouts own child geometry and clear child anchors. Do not mix layout-managed
geometry with anchors or competing bindings. Only fill-enabled children consume
extra space; a non-fill child keeps its preferred size even when it overflows a
smaller cell. Cells and the children placed in them start on whole pixels,
so surplus space is not spread in fractions; a fractional implicit size used as
the preferred size is rounded up, so such a child gets the next whole pixel. Linear spacing defaults to 5. Layout direction, alignment, stretch
and uniform-cell options are supported. Uniform cells include margins; children
still honor fill, maximum size and alignment inside them. Their common minimum
is the largest cell minimum, their maximum is the smallest cell maximum (raised
to the common minimum if necessary), and their preferred hint is the bounded
average of cell preferences. An explicitly sized layout can have larger cells
while the children remain capped at their own maxima.

## Declarative DSL

The macros in `circle/declarative.hpp` configure the same native objects as
the imperative API; there is no second object model or runtime parser.

```cpp
#include <circle/declarative.hpp>
#include <circle/rectangle.hpp>
#include <circle/text.hpp>

COMPONENT(circle::rectangle, message_panel)
{
    circle::property<std::string> message{"Hello"};
    DECLARE(circle::text, caption);

    BODY(message_panel)
    {
        root->color = 0x243040;
        CHILD(circle::text, caption)
        {
            anchors.center_in(parent);
            obj.text = BIND_EQ(root->message);
            obj.color = circle::white;
        }
    }
};
```

Create it normally with `view.content_item()->add<message_panel>()`. Imperative
setup can freely follow declarative construction.

| Macro | Meaning |
| --- | --- |
| `COMPONENT(base, name)` | Declare a C++ struct derived from base. |
| `BODY(name)` | Static construction body for this explicit component type. |
| `DECLARE(type, name)` | Public owned child reference; matching CHILD reuses it. |
| `CHILD(type, name)` | Attach/configure a child under the current obj. |
| `CHILDREN(source, type)` | Repeater over a typed list model. |
| `SLOT` | Signal handler body: a mutable lambda capturing `root`. |

Like QML properties, members written anywhere in a COMPONENT stay public,
including after DECLARE or BODY.

Inside a body, `root` is a tracking pointer to the component and `obj` is a
reference to the current object. A CHILD block also has `parent` (the enclosing
item), the child's tracking pointer named by its second argument, and `anchors`
for a visual child. Use `root->property` or `obj.property`, never implicit
`this`: BODY is static.

After a CHILD block closes, use `child_name->property` to reach the child, not
the block's `obj`. Use DECLARE when an earlier sibling needs to refer to a child
before its CHILD block runs, or when callers need a public child reference.
Match DECLARE and CHILD names exactly; lookup is by tag, not just by type.

Capturing a tracking pointer by value makes it const inside an ordinary lambda;
use a mutable lambda when assigning through it, as in the imperative example.
`SLOT` expands to `[root]() mutable`, a parameterless handler like a QML
`onClicked:` block. Reach other children through `root`, so DECLARE the ones
it uses:

```cpp
obj.clicked += SLOT
{
    root->caption->text = "Clicked";
};
```

Write an explicit lambda for signals with arguments or other captures.
CHILDREN forms a lambda expression and needs a semicolon after its block.

COMPONENT inheritance supports multiple BODY/DECLARE levels. Base bodies run
before derived bodies; inherited public children and protected declaration tags
can be reused without allocating a duplicate. Always give BODY the current type.
Qualify types when a property hides their name, for example
`CHILD(circle::text, caption)` inside a text-derived component.

Some controls keep their children somewhere else than in themselves, like the
default property of the QML type. `CHILD`, `add<T>()` and `add(child)` follow that:

| Parent | A child goes to |
| --- | --- |
| `scroll_area` | the scrolled content; `parent` is the viewport |
| `pane`, `frame`, `group_box`, `tool_bar`, `popup`, `dialog`, `drawer` | `content_item` |
| `tab_bar`, `dialog_button_box` and other `container`s | the content items, as with `add_item()` |
| `menu` | a row for any item, a submenu for a `menu` |
| `menu_bar` | a bar item for a `menu` |

```cpp
CHILD(menu, context)
{
    CHILD(menu_item, cut) { obj.text = "Cut"; }
    CHILD(menu, sort)
    {
        obj.title = "Sort by";
        CHILD(menu_item, name) { obj.text = "Name"; }
    }
    CHILD(menu_separator, line) {}
    CHILDREN(root->recent_files, menu_item)
    {
        obj.text = BIND_EQ(model);
    };
}
```

The type of the pointer makes no difference: `add()`, `insert()` and `insert_after()`
on an `item_ptr` to a `pane` also reach its content. A component of your own does the
same by overriding `child_host()`, which returns the item for the children. Create
that item with `add_internal<T>()`, which always adds to the component itself:

```cpp
struct card : circle::item
{
    card() { body = add_internal<circle::column>(); }
    circle::item& child_host() override { return *body; }

    circle::tracking_ptr<circle::column> body;
};
```

`CHILDREN` puts its items at its own place among the declared ones, and keeps them
there when the model changes. In a `menu_bar` repeat `menu_bar_item`s. To place an item over a `scroll_area` instead of inside it, make
it a sibling.

Non-item CHILD objects are constructed with their enclosing item when supported,
otherwise by their default constructor. They have no anchors or children.
A DECLARE object without a default constructor remains null until CHILD creates
it. For repeated children:

```cpp
CHILD(circle::row, entries)
{
    CHILDREN(root->entry_model, message_panel)
    {
        obj.message = BIND_EQ(model);
        obj.opacity = BIND((index, i), i % 2 ? .7f : 1.f);
    };
}
```

Here `entry_model` is a `trackable<vector_model<std::string>>`. The names `model` and `index`
are reactive row value/index properties, not container globals. Generated items
belong to the enclosing row, not the invisible repeater itself. See the
[declarative example](../examples/demo-declarative/demo_declarative.cpp).

`repeater<T>::count` stays zero until both the model and delegate are
configured. Use `item_at(index)` to check whether a delegate exists.
ComboBox, Menu, Container and ListView also expose a read-only `count`
property. For example, `button->enabled = BIND((combo->count, n), n > 0);`
enables a button whenever the combo box has options.

## Component catalogue

Include `circle/<type>.hpp`, or `circle/controls/<type>.hpp` for GUI controls;
templates/value types may share their owner's header. `circle/controls.hpp`
includes every GUI control, and `circle/all.hpp` includes the whole public API,
the declarative macros and `BIND`; the examples use the latter. This is the native API catalogue; the
[QML coverage table](qml-guide.md#coverage-inventory) separately identifies
partial compatibility.

| Area | Public types |
| --- | --- |
| Visual tree and control base | `object`, `item`, `focus_scope`, `control` |
| Drawing | `rectangle`, `canvas`, `context_2d`, `shape`, `shape_path`, `path_line`, `path_angle_arc` |
| Display text | `text` (alias of `text_item`), `label`, `font` |
| Editors | `text_input`, `text_edit`, `text_field`, `text_area`, `password_field` |
| Input validation | `validator`, `int_validator`, `double_validator`, `regular_expression_validator` |
| Images | `image`, `border_image` |
| Input | `mouse_area`, `pointer_handler`, `tap_handler`, `drag_handler`, `shortcut` |
| Data transfer | attached `drag`, `drop_area`, `drag_event` |
| Positioning | `row`, `column`, `grid`, `flow`, `anchors` |
| Layouts | `row_layout`, `column_layout`, `grid_layout`, `stack_layout`, `layout_attached` |
| Models and views | `list_model<T>`, `vector_model<T>`, `repeater<T>`, `list_view<T>`, `grid_view<T>`, `table_model<T>`, `vector_table_model<T>`, `list_table_model<Row, T>`, `table_view<T>`, `horizontal_header_view`, `vertical_header_view`, `tree_model<T>`, `vector_tree_model<T>`, `tree_view<T>`, `tree_view_delegate` |
| Dynamic content | `component`, `loader`, `stack_view` |
| Scrolling | `flickable`, `scroll_area`, `scroll_bar`, `scroll_indicator` |
| Buttons | `abstract_button`, `button`, `tool_button`, `check_box`, `radio_button`, `switch_control`, `button_group` |
| Value controls | `slider`, `dial`, `progress_bar`, `busy_indicator`, `spin_box`, `double_spin_box`, `combo_box` |
| Containers | `container`, `pane`, `frame`, `group_box`, `tab_bar`, `tab_button`, `tool_bar`, `tool_separator`, `menu_bar`, `menu_bar_item`, `separator` |
| Overlays | `popup`, `drawer`, `menu`, `menu_item`, `menu_separator`, `tool_tip`, `dialog`, `dialog_button_box` |
| Effects | `multi_effect`, `shader_effect`, `shader_effect_source`, `rectangular_shadow`, `glow`, `rectangular_glow`, `inner_shadow`, `drop_shadow`, `opacity_mask`, `radial_gradient`, `conical_gradient` |
| Animation | `animation`, `number_animation`, `sequential_animation`, `parallel_animation`, `property_animation<T>`, `color_animation`, `pause_animation`, `property_action<T>`, `behavior<T>`, `transition` |
| Accessibility | attached `accessible`, `accessible_node`, `accessibility_adapter` |
| Host and timing | `runtime`, `application`, `scene`, `window`, `screen`, `timer`, `embedded_view`, `file_dialog`, `folder_dialog` |

### Drawing, colors and images

`color` has 8-bit RGBA channels: `color{80, 120, 200, 128}`.
A hexadecimal integer is RGB with full alpha; `argb(0xAARRGGBB)` supplies alpha.
`gradient` contains ordered `gradient_stop` values and an `orientation`, vertical by
default; without stops it paints nothing. `font` has reactive family, point/pixel size, weight (`font_weight::light`…), bold, italic,
underline, strikeout and capitalization members. `easing` supplies numeric
easing functions. The Quad/Cubic/Quart/Quint/Expo/Circ/Back/Elastic/Bounce
In/Out/InOut/OutIn families match Qt's default QEasingCurve parameters for
progress in [0, 1]. InOutBack scales overshoot by 1.525; OutInElastic and
OutInBounce retain the default amplitude across half-sized changes. Expo keeps
Qt's small interior endpoint corrections. Back/Elastic values may overshoot.

Rectangle supports fill color, gradient, border, overall/per-corner radius and
antialiasing. Oversized corner radii are scaled to fit the rectangle.
Shape owns paths containing typed line/angle-arc commands with fill and stroke
settings, including dash patterns measured in stroke widths.

Image loads a local source during polish and publishes natural and painted sizes.
As in QML, `status` (null/ready/loading/error) and `progress` report the load,
and failures are reported through the diagnostics handler. With
`asynchronous = true` the file is read and decoded on a worker thread; the item
shows nothing until `status` becomes ready, a newer source cancels an older
load, and destroying the item discards its result. Decoded pixels are shared
through the runtime's bounded `runtime::images()` cache (64 MiB by default;
`set_capacity()`, `clear()`, `remove(source)`); set `cache = false` to bypass it.
One image may take 256 MiB of pixels, which is 8192x8192: a file of a few bytes can
claim any size, so a larger one fails with `status` error. Change that with
`runtime::images().set_allocation_limit()`. The limit also covers icons and BorderImage,
but not SVG files.
Fill modes are stretch, preserve_aspect_fit, preserve_aspect_crop, tile,
tile_vertically, tile_horizontally and pad; horizontal/vertical alignment select
placement. As in QML, `preserve_aspect_fit` derives the other implicit dimension
from the source's aspect ratio when exactly one dimension is explicit. Tiling,
crop and pad stay within the item rectangle. The smooth property defaults to
true and selects linear sampling; false selects nearest-neighbor sampling.
BorderImage is nine-slice with independent stretch/repeat/round axes. It always
loads synchronously. A failed source clears the image and natural size and reports
a resource diagnostic once per load attempt.

#### Drawing with your own code

`canvas` calls your function with a `context_2d` that has the commands of QML
Context2D: paths, curves, transforms, clipping, gradients, dashes and text.

```cpp
auto chart = view.content_item()->add<circle::canvas>();
chart->width = 200;
chart->height = 100;
chart->paint += [&values](circle::context_2d& ctx) {
    ctx.begin_path();
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        ctx.line_to(i * 10.f, 100 - values[i]);
    }
    ctx.stroke_style = circle::color{0x28, 0x78, 0xd0};
    ctx.line_width = 2;
    ctx.stroke();
};
values_changed += [chart]() mutable { chart->request_paint(); };
```

`paint` runs before the first frame, after a change of size and after
`request_paint()`. Every paint starts from an empty canvas, while QML keeps the old
picture. The commands are recorded, so the drawing stays sharp at any scale and costs
no repainting while other things on the screen change. Styles are members, so
`ctx.fill_style = circle::red` replaces a setter, and `save()`/`restore()` keep them.
Images, shadows, patterns and composite modes are missing.

### Text and editing

Display text supports alignment, wrapping, font fitting/minimum sizes, style
colors, capitalization and elision. Fit keeps an already-fitting requested font size.
Each line of `text`, `text_input`, `text_edit` and of control labels (buttons,
check boxes...) is the font's ascent plus descent rounded up to whole pixels,
without leading, so `implicit_height` is a whole number of pixels per line (an
empty text is one line high). The read-only `line_count` of `text` reports the
number of laid-out lines, as Qt's `Text.lineCount`. A `text` whose width is
zero or negative is laid out unwrapped whatever its `wrap_mode`, as in Qt. A tab
in a `text` advances to the next multiple of 80 pixels (Qt's default tab stop).
`maximum_line_count` (default: the largest `int`; zero or negative shows every
line) hides the lines after it and limits `line_count` and `implicit_height`;
`implicit_width` is then the widest of the first `maximum_line_count` unwrapped
lines. Qt computes that width from the wrapped layout when wrapping truncates
the text, so for wrapped, truncated text the two can differ.

`elide` replaces text that does not fit by an ellipsis:

| `elide` | Result |
|---|---|
| `elide_none` (default) | text runs past its width |
| `elide_right` | `The quick …` |
| `elide_middle` | `The … dog` |
| `elide_left` | `…e lazy dog` |

```cpp
label->width = 120;
label->elide = text::elide_right;
```

It needs a width smaller than `implicit_width`; a `text` that keeps its implicit
width never elides. "Right" is the end and "left" the start of the text, also
for right-to-left text. The read-only `truncated` tells whether anything was
elided or left out, for example to show a tool tip.

As in Qt, the middle and left modes only apply to text of one line. With
`elide_right`, wrapped text or text with line breaks shows the lines that fit
the `height` and `maximum_line_count`, at least one, and ends the last of them
with an ellipsis. Without either limit, text with line breaks is not elided and
its long lines run past the width. Elision changes neither `implicit_width` nor
`implicit_height`, except that `maximum_line_count` still limits the height.

Labels of buttons, check boxes, radio buttons, switches, tabs and menu items,
GroupBox and Dialog titles, ComboBox rows and TextField/TextArea placeholders
end with an ellipsis when they are too long for one line. The current text of a
ComboBox is clipped instead, as in Qt's Basic style.

On native platforms Text, TextInput and TextEdit shape text with HarfBuzz:
kerning, ligatures and complex scripts such as Arabic or Devanagari render
correctly, missing characters fall back to a system font that has them (emoji,
CJK, Hebrew…), right-to-left runs are reordered, and wrapping uses Unicode line
break opportunities (including between CJK ideographs). WebAssembly builds use
the simpler glyph-advance layout without fallback or bidi reordering.

`align_by_text_direction` (on Text, TextInput, TextEdit and the controls built
on them) decides whether `align_left` follows the reading direction of the
content, which is that of its first strong character. It is `true` by default:

| `horizontal_alignment` | Left-to-right text | Right-to-left text |
|---|---|---|
| `align_left` (default) | left | right |
| `align_hcenter` | center | center |
| `align_right` | right | right |

`horizontal_alignment` and `vertical_alignment` are the same types for Text, Image, the
editors and layout hints, where values of both combine: `align_right | align_bottom`.

`effective_horizontal_alignment` reports the side actually used. Set the flag
to `false` to use `horizontal_alignment` exactly as given:

```cpp
label->align_by_text_direction = false;
label->text = "שלום"; // stays at the left edge
```

The flag only moves the text; Hebrew and Arabic are read from right to left
either way. As in Qt Quick, every TextEdit paragraph follows that one alignment,
while each paragraph keeps its own reading order. Control labels follow the
same rule as the unaligned Text items of the Qt Quick styles: a right-to-left
CheckBox, RadioButton or Switch label, GroupBox title or ComboBox text ends at
the control's right edge (before the ComboBox arrow), while the indicator stays
at the left because Circle has no LayoutMirroring. Button and menu labels keep
their left or centered alignment, as Qt's IconLabel does.

Input methods receive a Qt-style query of the focused editor (surrounding text,
cursor and anchor positions, hints and caret rectangle) and may replace text
around the caret when committing. A scene's read-only `input_panel_visible`
and `input_panel_rectangle` follow the on-screen keyboard as reported by the
host (SDL windows report visibility only).

Editing follows grapheme clusters, as Qt does: Left/Right, Shift-selection,
Delete and mouse hit testing never split a cluster such as "é" written with a
combining accent or a ZWJ emoji sequence, while Backspace removes one code
point so a combining mark can be removed alone. Password echo shows one mask
character per cluster. Public positions remain UTF-16 code units.

`text_input` is single-line; `text_edit` is multi-line plain text.
Both provide selection, clipboard, undo/redo, preedit composition, padding,
alignment and cursor navigation. Text remains UTF-8; public positions and
lengths count UTF-16 code units and snap positions inside a code point to its
start. Assigning text clears undo history; assigning cursor position clears
selection. Prefer `get_text(start, end)` for extracting a range rather than
scanning the entire document on every cursor update.

Shared observable state includes length, selection_start/end, selected_text,
cursor_rectangle, content_width/height, can_undo/redo/paste,
input_method_composing and preedit_text. Methods include clear, copy, cut, paste,
undo, redo, deselect, select, select_all, select_word, get_text, insert, remove,
move_cursor_selection, position_at and position_to_rectangle.
`editing_finished` reports focus loss; `text_edited` reports user edits, not
programmatic assignments.

TextInput additionally has echo modes normal/no_echo/password/password_echo_on_edit,
password_character, maximum_length (32767), auto_scroll, display_text and accepted.
Enter emits accepted/editing_finished and may propagate to ancestors.

A `validator` (observed, not owned) restricts TextInput, TextField and
PasswordField like QML: an edit whose result validates as `invalid` is
rejected, `acceptable_input` reports whether the current text is acceptable,
and Enter or focus loss emit `accepted`/`editing_finished` only for acceptable
text, after trying the validator's `fixup()`. Assigning `text` is not validated.
`int_validator` and `double_validator` (bottom/top, decimals, standard or
scientific notation) use the C locale; `regular_expression_validator` matches
the whole input and treats a prefix of a possible match as intermediate.

```cpp
#include <circle/validator.hpp>

auto port = view.content_item()->add<circle::int_validator>();
port->bottom = 1;
port->top = 65535;
field->validator = port;
```

Its pattern subset covers literals, `.`, classes, `\d \w \s` and negations,
groups, alternation and greedy quantifiers; backreferences and lookaround are
reported as invalid patterns. TextArea has no validator, as in Qt.

`input_mask` uses the Qt mask syntax (`A a N n X x 9 0 D d # H h B b`,
`> < !` case switches, `\` escapes and an optional `;blank` suffix). Typing
overwrites input positions and skips literals, Backspace/Delete blank a
position, and `acceptable_input` requires every required position. Unlike Qt,
`text` holds the complete masked string including literals and blank
characters; validators see the string without blanks, as in Qt.

```cpp
field->input_mask = ">AA-9999;_";   // text starts as "__-____"
```
Masked content cannot be copied/cut. TextEdit adds no_wrap/word_wrap/wrap_anywhere/wrap,
tab_stop_distance (80), select_by_keyboard, line_count and append().
Unlike `text`, a wrapping TextEdit also wraps at a text width (width minus
horizontal padding) of zero, one character per line; only a negative text width,
such as a TextArea narrower than its padding, lays the text out unwrapped, as in Qt.
It normalizes CR/CRLF and accepts line breaks and tabs. As in QML, select_by_keyboard
defaults to `!read_only` until assigned; when false, arrow/Home/End/Page keys neither move
the caret nor are accepted, so a read-only TextArea leaves them to its parent.

TextField and TextArea add themed backgrounds and placeholders; their colors,
font size and padding (and a Label's color and font size) follow the scene
theme until explicitly assigned, and an assigned value stays even when a later
theme passes through it. Assigning exactly the value the current theme already
gives is not a change, so such a property keeps following the theme.
With `align_by_text_direction`, the placeholder aligns by its own direction, so
a Hebrew or Arabic placeholder starts at the right even though the empty text
aligns left.
PasswordField adds a reveal button. Editors offer a built-in right-click/touch-hold
context menu. Panes, which include `scroll_area` and `tool_bar`, are focus scopes, so
`focus = true` on an editor inside of one waits until the pane has focus; use
`force_active_focus()` to start typing there. Add a TextArea to a `scroll_area` for viewport
width, cursor following, viewport-fixed background and page navigation; merely
placing it under Flickable does not establish that attachment.

#### Markdown (experimental)

`circle::experimental::markdown_view` shows a Markdown document. Its interface may
change in any version, and `circle/all.hpp` does not include it.

```cpp
#include <circle/experimental/markdown_view.hpp>

auto area = window.content_item()->add<circle::scroll_area>();
auto page = area->add<circle::experimental::markdown_view>();
page->width = 600; // the text wraps here
page->text = "# Title\n\nText with **bold** and [a link](#title).";
area->content_height = BIND_EQ(page->implicit_height);
page->link_activated += [=](const std::string& link) mutable {
    if (link.starts_with("#"))
    {
        area->content_y = page->anchor_position(link.substr(1)).value_or(0);
    }
};
```

It understands CommonMark with the tables, strikethrough, task lists and bare `https://`
addresses of GitHub. The view opens no links itself. `hovered_link` and `link_hovered`
report the link under the pointer, and `headings()` lists the headings for a table of
contents.

`font`, `color` and `link_color` follow the theme until you set them. Code uses
`code_font_family`, by default a font of the system with letters of equal width. Browsers
offer none, so add one to the application there and name it, or code appears in the
default font.

Text is selected with the mouse as in TextEdit: drag, double-click a word, triple-click a
line, or click with Shift. Ctrl+C and Ctrl+A work while the view has focus, and a
right-click opens a menu. A finger scrolls instead and selects a word when held. The view
therefore keeps mouse presses from the items below it; set `select_by_mouse = false` to
let them through. `selected_text`, `select()`, `select_all()`, `copy()` and
`persistent_selection` have the meaning they have in `text_edit`. Copied text has no
formatting: blocks and table rows are on lines of their own, with tabs between cells, and
code keeps its tabs.

What is missing: images appear as their description, HTML tags are left out, links cannot
be reached with the keyboard, dragging a selection past the edge does not scroll, and long
lines of code wrap instead of scrolling. In a right-to-left paragraph with several styles or links, the
order of left-to-right parts next to each other can be wrong.

### Models and dynamic content

`list_model<T>` exposes typed rows and insert/remove/change/reset notifications;
`vector_model<T>` supplies vector-backed storage. Change a row with `set(index, value)`
or, in place, with `update(index, [](T& row) { … })`; both tell the views.
`move(from, to, count)` moves rows: the views keep the delegates of these rows, and
`current_index` of a `list_view` follows its row. Repeater's `count` stays
zero until a delegate is configured, then follows the model's row count.
`item_at(index)` returns an `item_ptr` that becomes null when its delegate
is destroyed. An invalid index or a row without a delegate returns an empty
handle.
Delegate setup may insert, remove
or reset model rows. Direct mutations in setup update role/index/count bindings
before returning, and setup for newly inserted rows may run reentrantly. Active
rows are not constructed twice. Edits from role/binding notifications generated
by model updates are visible synchronously as well. Later nested writes take
precedence over an outer range notification. Incremental changes preserve
unaffected delegates. Assigning another model disconnects the old one.

#### Model lifetime

`list_view<T>` and `repeater<T>` accept a `tracking_ptr<list_model<T>>`.
For a local variable or member, wrap the concrete model in `trackable`.
For a movable owner, use `make_ptr`. Both owners convert to the tracking
pointer automatically. Existing code that passes a bare model by reference
must wrap the model and use `->` to access its rows.

```cpp
auto view = make_ptr<list_view<int>>();
{
    trackable<vector_model<int>> rows{{10, 20, 30}};
    view->set_model(rows);
    rows->append(42);
    assert(*view->count == 4);
}
assert(*view->count == 0);

auto rows = make_ptr<vector_model<int>>();
view->set_model(rows);
view->set_model(nullptr);
```

The view borrows the model. Destroying the owner or calling
`set_model(nullptr)` clears the count and removes the delegates.
ListView clears `current_item`, sets `current_index` to -1 and retires
the old delegates until the next polish. A delegate callback already
in progress can finish before ListView applies the reset.

The `index` and data properties passed to delegate setup remain readable in
the delegate's destructor. A retired ListView delegate has index -1 and keeps
its last data value. Avoid saving references to these properties beyond the
delegate's lifetime.

#### ListView

ListView recycles its delegates in either orientation.

A vertical view gives each delegate its own width and each row takes the height of its
delegate, also when that changes later; a horizontal view swaps the axes. So a
delegate needs a height, explicit or implicit, such as that of a wrapped text or a
column. Without one, every row is 0 high and the view creates them all. Rows that
were never shown count in `content_height` with the average of the others, so it
changes a little while you scroll. Rows changing before the first visible one leave
the visible rows where they are. `spacing` separates the rows.

`set_header<T>()` and `set_footer<T>()` add an item before the first and after the last
row that scrolls with them, for example a title or a "load more" button:

```cpp
auto title = view->set_header<circle::label>();
title->text = "Tracks";
```

`position_view_at_beginning()` and `position_view_at_end()` show them, while
`position_view_at_index()` counts rows only.

`set_section<T>()` puts a label above the first row of each group of rows with an equal
text. Sort the model by that text. `current_section` names the group at the start of the
view, and `current_label_at_start` keeps its label there until the next one pushes it out:

```cpp
view->set_section<circle::label>(
    &track::album, [](circle::label& label, circle::property<std::string>& album) {
        label.text = BIND_EQ(album);
    });
view->current_label_at_start = true;
```

A label that stays at the start needs a background of its own, because rows pass under it.

Set `cell_size` above 0 to give every row that size without measuring it. That makes
`content_height` exact from the start:

```cpp
view->cell_size = 40;
```

Like Flickable, ListView does not clip: rows at the edges can reach outside it.
Set `clip = true` when something next to the view would be covered.

ListView keeps a `current_index` and publishes `current_item` while that row is
instantiated. As in QML, assigning a model selects its first row, and insertions
and removals keep the same row current. Assign -1 after `set_model()` for no
current row: it stays that way until you assign another index or model, or the
user presses an arrow key. An index without a row is kept too, with an empty
`current_item`. `model->reset()` does not change the index, even when the model
was empty before. An index assigned before the first `set_model()` is kept.
A model reset or a new model scrolls back to the beginning and
then brings the current row into view. Up/Down (Left/Right when horizontal) move the current row while
the view has active focus; `key_navigation_wraps` wraps at the ends. Changing the
current row scrolls it into view. `set_highlight<T>()` creates a view-owned
highlight under the delegates that moves to the current cell over
`highlight_move_duration` ms (or at `highlight_move_velocity` px/s when -1).
`position_view_at_index(index, mode)` with beginning/center/end/visible/contain
and `index_at(x, y)` work in content coordinates. These internal moves (key
navigation, model changes, positioning) keep a binding on `content_x`/`content_y`
or `current_index`; it applies again when its sources change.

```cpp
auto highlight = view->set_highlight<circle::rectangle>();
highlight->color = 0xdde8ff;
view->current_index = 3;
```

#### GridView

`grid_view<T>` shows rows of a model in cells of `cell_width` by `cell_height`, as many
beside each other as fit. It shares models, delegates, the current row, highlight,
transitions, header and footer with ListView. Delegates keep their own size, so set it:

```cpp
auto covers = view.content_item()->add<circle::grid_view<album>>();
covers->cell_width = covers->cell_height = 120;
covers->set_delegate<circle::image>(
    [](circle::image& cover, circle::property<int>&, circle::property<album>& data) {
        cover.width = cover.height = 110;
        cover.source = BIND((data, value), value.cover);
    });
covers->set_model(albums);
```

`flow_top_to_bottom` fills columns and scrolls sideways. The arrow keys move by a cell
or by a line.

#### TableView

`table_view<T>` shows a `table_model<T>` and scrolls in both directions. Only the cells
in view have delegates. `vector_table_model<T>` stores its cells, and
`list_table_model<Row, T>` shows an existing list model with a function or member for
each column:

```cpp
circle::trackable<circle::list_table_model<person, std::string>> cells{
    people, std::vector<std::function<std::string(const person&)>>{
                &person::name,
                [](const person& value) { return std::to_string(value.age); }}};

auto table = view.content_item()->add<circle::table_view<std::string>>();
table->clip = true;
table->set_delegate<circle::label>(
    [table](circle::label& cell, circle::property<int>& row, circle::property<int>&,
            circle::property<std::string>& data) {
        cell.text = BIND_EQ(data);
        cell.font.bold = BIND((row, r), (table->current_row, current), r == current);
    });
table->set_model(cells);

auto titles = view.content_item()->add<circle::horizontal_header_view>();
titles->labels = std::vector<std::string>{"Name", "Age"};
titles->sync_view = table;
titles->cell_clicked += [](circle::table_cell cell) { sort_by(cell.column); };
```

The table sets the size of its delegates. A column is as wide as the widest implicit width
among the cells shown first, a row as high as the highest implicit height. The sizes then
stay until `force_layout()`. `set_column_width()` or a function given to
`set_column_width_provider()` sets them instead; 0 hides a column. Rows have the same
functions. `resizable_columns` lets the user drag the borders, which is on in a
`horizontal_header_view`. `vertical_header_view` numbers or names the rows.

Arrow keys, Home, End, Page Up, Page Down and clicks move `current_row` and
`current_column`. Shift with these keys selects cells, and moving without it clears the selection. Set
`selection_behavior` to `select_rows` or `select_columns` to select whole ones, and
`select_by_mouse` to select with clicks, Shift or Ctrl and clicks, and drags of the mouse.
`select()`, `select_all()`, `selected_cells()`, `selected_rows()`, `is_selected()` and
`selection_changed` are for your code. A delegate shows its state with an attached object:

```cpp
auto& state = cell.attached<circle::table_cell_state>();
cell.color = BIND((state.selected, selected), selected ? circle::red : circle::black);
```

The selection stays with its cells when rows or columns are inserted, removed or moved.
In a TreeView, collapsing a row takes the rows below it out of the selection.

`set_editor<T>()` makes cells editable. One function fills the editor from the value of the
cell, the other stores the result in your model:

```cpp
table->set_editor<circle::text_field>(
    [](circle::text_field& editor, const std::string& value) {
        editor.text = value;
        editor.select_all();
    },
    [names](circle::table_cell cell, circle::text_field& editor) {
        names->set(cell.row, cell.column, *editor.text);
    });
```

A double click, Return or F2 opens it; `edit_triggers` selects these and two others, and
`edit()` opens it from code. Return and leaving the editor commit, Tab commits and goes on
with the next cell, and Escape cancels. `set_editable()` limits which cells can be edited.
Any item can be an editor, for example a `combo_box`.

`sync_view` makes any table follow the sizes and position of another
one, in the directions given by `sync_direction`.

#### TreeView

`tree_view<T>` is a table whose first column expands and collapses. `vector_tree_model<T>`
stores a tree; `append()` returns the node to add children to:

```cpp
circle::trackable<circle::vector_tree_model<std::string>> files{2};
const auto source = files->append(circle::root_node, {"src", ""});
files->append(source, {"main.cpp", "4 kB"});

auto tree = view.content_item()->add<circle::tree_view<std::string>>();
tree->clip = true;
tree->set_model(files);
tree->expand_recursively();
```

Rows are the nodes that are not below a collapsed one; `node_at()` and `row_of()` convert
between them. `expand()`, `collapse()`, `toggle_expanded()` and `expand_to(node)` change
what is shown, and `expanded` and `collapsed` report it. Columns without a width of their
own grow when a row expands. A collapsed row remembers what was
expanded below it. The user clicks the arrow, double-clicks the row, or presses Left and
Right. When the current row disappears below a collapsed one, that one becomes current.

Trees of texts have a delegate. Other types need one, which gets the value together with
its place in the tree:

```cpp
tree->set_delegate<circle::label>(
    [](circle::label& cell, circle::property<int>&, circle::property<int>&,
       circle::property<circle::tree_item<file>>& data) {
        cell.text = BIND((data, item),
                         std::string(item.depth * 4, ' ') + item.value.name);
    });
```

Derive from `tree_model<T>` to show a tree you already have. Everything described for
TableView, such as column widths and header views, works here too.

Loader is optional: a `component` factory returns an owned `ptr<item>`, and
`loader` retains the created item. `set_component<T>(setup)` owns its factory;
setup may be mutable and retains its captured state between creations. An
externally assigned `source_component` must retain its own owner. An active
component factory retains its callable and captures until it returns or throws,
even if it deletes its Component or Loader. Repeated and nested calls share the
same mutable callable; creation does not copy/reset its captured state.
Loader exposes active, asynchronous and observable item/status/progress, plus
loaded(). Status is null/loading/ready/error. Progress reports source readiness:
a prepared native component is 1, including inactive, deferred and failed item
creation; an absent source is 0. As with QML, this is independent of incubation.
Property observers notify actual progress value changes; they do not reproduce
Qt's extra progressChanged emissions when its value remains 1.
Each explicitly sized Loader axis controls the corresponding child dimension
when the Loader geometry changes. Unspecified axes retain the child's own size
bindings. The Loader's implicit size comes from the child's actual dimension on
unspecified axes and its implicit dimension on explicitly sized axes. A same-value
width/height assignment still makes that Loader axis explicit; its implicit size
refreshes during polish even without a geometry notification. Asynchronous means
deferred owner-thread polish, not background creation.

StackView takes ownership on push/replace; pop returns the removed page owner.
It retains the first page, hides non-current pages, resizes pages to its viewport
and exposes current_item/depth/empty/busy as observable state. As in Qt, its
implicit size is 0×0 whatever the pages or the theme, so give it a size or a
fill hint in a layout. It does not clip by default either: content wider or
taller than a page, or a page sliding in during a transition, is drawn outside
the view unless `clip` is set. Replace/clear
destroy removed pages. Navigation from reentrant mutation callbacks is ignored.

## Input and interactions

MouseArea provides press/click/release/hold/double-click/motion event payloads,
wheel, cancellation and a drag group. Its pressed property is distinct from
`pressed_changed(mouse_event&)`, which carries an accept/ignore decision.
Each accepted button produces its own release and click; unaccepted buttons do
not prolong `pressed`. Rejecting a press clears the accepted sequence. Payload
handlers observe the updated `pressed`/`contains_press` state, while their change
notifications follow the payload handler. Drag remains active during release.
An accepted double click suppresses its subsequent ordinary click; an accepted
hold suppresses the click. A successful system move cancels the gesture.
If a pressed handler hides, disables or unloads its target, the accepted press
remains consumed; explicitly setting `mouse.accepted=false` still passes it
below. Containment callbacks may remove their item. Destruction removes the
item's routes without emitting canceled or hover signals on the dying item.

`children_rect` is the bounding rectangle of all direct children in local
coordinates, including hidden children and negative offsets. With no children
it is an empty rectangle at the origin.

The `z` property accepts fractional values, so a sibling at `0.5f` appears
between siblings at `0` and `1`. The read-only `children_width` and
`children_height` measure the furthest right and bottom edges of visible
children from the origin, with a minimum of zero.

Press targeting visits children with nonnegative z before their parent and negative
z children after it. A parent's rejected press can therefore reach a negative
child. This also applies when the child extends beyond its parent's bounds,
subject to clipping.

`hover_enabled` defaults to false. With hover enabled, the top eligible sibling
and its containing hover-enabled ancestors receive hover. During a parent's grab,
previously hovered descendants retain their state without receiving motion;
a sibling with hover
disabled still accepts presses but lets hover pass below it. Scene refreshes this
path before rendering after visibility, stacking, geometry or clipping changes,
even without a new pointer move. `mouse_area::enabled` affects that area's own
input. Changing it does not cancel an already accepted sequence: motion and
release still reach the grabber. Disabling Item.enabled or hiding an item or
ancestor cancels that subtree's active input. During an item grab, sibling hover
is suppressed; the grabber remains in hover bookkeeping until its sequence ends,
so a subsequent frame can transfer hover correctly after release.

Pointer handlers are non-visual scoped objects. Their parent fixes the input
scope; target is independently writable. TapHandler supports passive/exclusive
gesture policies and long/multiple taps. Its drag threshold compares each scene
component independently, so an 8-by-8 move remains a tap at threshold 10.
For both TapHandler and DragHandler, accepted_buttons filters mouse/pen input;
mouse_buttons::none makes button state irrelevant, and touch points bypass that
filter. DragHandler crosses a threshold before
taking an exclusive grab; as in Qt Quick its translation counts from the press,
so the target catches up with the pointer on activation. An enabled component
must exceed drag_threshold; a dominant movement along a disabled axis keeps the
handler passive until the direction turns toward an enabled one. Equal diagonal
components can activate the remaining enabled axis. Its active_translation
is zero at activation, updates from subsequent samples and resets when the grab
ends; persistent_translation accumulates the increments and remains afterward.
Release at the last sampled position does not publish another translation sample;
a changed release position supplies the final sample.
Translation uses logical scene units independently of the constrained target
position, even with transformed targets/ancestors or target=null. Centroid position
is local to the current handler scope and refreshes after target movement;
press_position keeps its initial local value. Axis bounds also constrain accumulated/external persistent_translation;
assigning that property does not reposition the target. It supports axis
constraints/snap modes and can collect translation with a null target. Passive grabs can coexist with item delivery;
exclusive takeover obeys both participants' grab permissions. Taking an item grab
also requires can_take_over_from_items and cancels that item's pending press before
activating the handler, so the drag cannot also click the item. An exclusive grab
retains its passive grab; normal completion releases exclusive then passive.
Cancellation notifies both held grabs, matching Qt 6.10's two canceled signals
for an activated DragHandler. Disabling a grabbed handler's own enabled pauses
its motion delivery until release, without canceled; parent availability changes
still cancel it.

Scene input accepts mouse, touch and pen payloads and routes each device/ID
press-to-release sequence independently, so two fingers can press two buttons
or drive two handlers at once; an item already pressed by one point ignores the
others. Releasing one touch updates stationary samples of the other active
handlers before ending that point's sequence. Handler points report `velocity` in pixels per second (from event
timestamps when the host provides them). SDL filters synthetic mouse
duplicates. Its Emscripten adapter reverses SDL's normalization against the
last canvas coordinate, preserving browser touch positions without size drift.
`send_sdl_input_event()` reconstructs button masks in delivery order
per scene and mouse ID, including presses that no item consumes; it does not use
the mouse state at the end of an SDL event batch. Motion and neutral pointer
events supply authoritative masks. Focus loss or a missing host release must call
`cancel_pointer_sequence()`, which cancels every active sequence.

Flickable follows the finger in its own (possibly transformed) coordinates and
keeps moving after a fast release, decelerating at `flick_deceleration`
(1500 px/s², with speed limited by `maximum_flick_velocity`) and stopping at
the content edge. `flick(x, y)` and `cancel_flick()` drive it
programmatically; `moving`, `dragging`, `flicking`, `horizontal_velocity`,
`vertical_velocity` and the movement/flick signals report progress, and
`interactive = false` disables dragging. As in Qt, dragging, flicking, the
wheel and moving content back into bounds after a resize (only the resized
axis) keep a binding on `content_x`/`content_y`, so a header flickable bound
to a view's `content_x` stays in sync. Key events propagate from
the focused item; Shortcut supports window/application contexts, chords,
alternative sequences, repeat and ambiguity (as in Qt, repeated presses of an
ambiguous sequence notify one shortcut at a time, newest first).
Declare it in a component like any other object, or create it with
`make_ptr<shortcut>(scene)`. It works while its item is hidden or disabled:

```cpp
CHILD(circle::shortcut, save_shortcut)
{
    obj.sequence = "Ctrl+S";
    obj.activated += [root] { root->save(); };
}
```

`key_event::key` names the key without the effect of Shift and `key_event::text` holds the
character it types with the held modifiers, empty for keys such as arrows. Keys of the
numeric keypad arrive as digits, operators or, without Num Lock, navigation keys. A
shortcut such as `"Ctrl++"` or `"Ctrl+?"` also matches the key that types the character
with Shift.

On macOS `Ctrl` means the Command key, as in Qt: `"Ctrl+S"` is ⌘S there, without a second
sequence, and menus and `native_text` show it that way. `key_modifiers::control` is Command
and `key_modifiers::meta` the Control key. Editors move the caret with Option and Command
and the arrows. Option types letters, so mnemonics such as `&File` do not work there. A
browser on an Apple computer behaves the same.

### Keyboard focus

`focus` requests keyboard focus inside the enclosing focus scope; `active_focus`
reports whether keys actually reach the item (or, for a scope, an item inside
it). Setting `focus = true` clears the previous request in the same scope.
Without explicit scopes, the whole scene behaves as one scope, so assigning
`focus` moves active focus directly. Requests on detached items are remembered
and adopted when the subtree enters a scene, unless that scope already has one.

```cpp
#include <circle/focus_scope.hpp>

auto toolbar = view.content_item()->add<circle::focus_scope>();
auto search = toolbar->add<circle::text_field>();
search->focus = true;   // remembered inside toolbar, not yet active
toolbar->focus = true;  // search now has active_focus
search->force_active_focus(circle::focus_reason::shortcut); // from anywhere
```

Use `force_active_focus()` when the target sits inside scopes that may not have
focus; it requests focus in every enclosing scope. Popups are focus scopes:
opening one whose `focus` is true moves active focus into it, and closing restores
the item that had active focus before it opened. Hiding or disabling an item or
an ancestor, or removing it from the scene, drops active focus while keeping
the `focus` request. Showing or enabling it again returns active focus, unless
another item has taken it. `scene::active_focus_item()` returns the receiving item.

Tab and Shift+Tab (also with Ctrl) move active focus when no item in the focus
chain accepts the key. Candidates are visible, enabled items with
`active_focus_on_tab`, visited in tree order and wrapping; traversal started
inside an open popup stays inside it. `item::next_item_in_focus_chain(forward)`
exposes the order and `scene::move_focus(forward)` performs the same move
programmatically, with `focus_reason::tab`/`backtab`.

Controls expose read-only `visual_focus`: active focus gained through Tab,
Backtab or a shortcut. Styles draw focus rings only for visual focus, so a
clicked button does not show one; editors highlight their frame whenever they
have active focus.

Button-family text supports Qt mnemonics: `"&Save"` displays "Save" with the
"S" underlined and Alt+S focuses (with the shortcut reason) and activates the
button; `"&&"` is a literal ampersand and a trailing `&` is dropped. Any
printable character can be a mnemonic (`"A & B"` uses Alt+Space). When several visible, enabled items share
a mnemonic, Alt+key cycles focus between them without activating. Inside an
open menu, the plain letter triggers the item. Mnemonics are searched inside the
open popup that has focus, otherwise in the scene content.

Controls derive `active_focus_on_tab` and click focus from `focus_policy`
(`no_focus`, `tab_focus`, `click_focus`, `strong_focus`). Buttons, sliders,
combo boxes and spin boxes default to `strong_focus`; menu items and passive
controls to `no_focus`. TextField and TextArea default to `tab_focus` and take focus
from a press because of `active_focus_on_press`. TextArea keeps
plain Tab for inserting a tab character, so leave it with Shift+Tab. As in Qt
Quick, Tab with Ctrl or Alt never moves focus, leaving it to shortcuts.
The Menu key or Shift+F10 opens an editor's context menu at the caret. Escape
or an outside press that closes a Dialog through `close_policy` rejects it.

Attached `drag` and `drop_area` implement internal data transfer separately
from movement. Bind drag activity to a handler, supply keys and MIME strings,
and accept drop events explicitly. MIME helpers expose text, HTML and URL lists,
and `get_data(format)` returns raw bytes for binary formats. A `payload`
(`drag_payload::make(value)`, read with `event.payload.get<T>()`) carries any
C++ value to drop areas of the same process without serializing it.
`drag_finished(action)` reports the result of a drop. After an accepted internal
drop, `target` retains the receiver until the next sequence; an ignored drop or
cancellation clears it. Changing `keys`, `source` or `supported_actions` during
an active drag sends leave/enter again, while changing `proposed_action` sends
a move event with the new proposal.
Incoming platform drops also work, with data only available at drop time.
With `drag_type = drag::automatic`, activating the drag asks the scene's host to
run an operating-system drag with `platform_services::start_drag`; without it, as in
SDL windows, the drag stays internal.

## Controls, themes and overlays

Set `scene::theme` (also inherited by Window) to `light_theme()`,
`dark_theme()` or a customized value:

```cpp
auto palette = circle::dark_theme();
palette.accent = 0xe36a2e;
palette.control_height = 30;
palette.animations_enabled = false;
view.theme = palette;
```

`adjust_theme()` changes the theme for one item and everything inside it. The function
changes only the values you name, so the others still follow the scene, for example
when it switches to the dark theme:

```cpp
delete_button->adjust_theme([](circle::theme& theme) {
    theme.accent = 0xd03030;
    theme.accent_hovered = 0xb02020; // also the border
    theme.control_font_weight = circle::font_weight::bold;
});
delete_button->highlighted = true;
```

Items of your own read their colors from `resolved_theme()` and override
`on_theme_changed()`. As in Qt Quick Controls, a popup starts from the theme of the
scene, not of the item that opens it, and has its own `adjust_theme()`; only the list
of a ComboBox looks like the box. `control_font_family`, `control_font_size` and
`control_font_weight` set the font of all controls.

Themes contain semantic colors, metrics and motion durations. Separate scenes
can use separate themes. Controls follow destination themes after reparenting.
Reduced motion disables style timers and settles animated visual state.

Buttons activate on left release inside the control or Space while focused
(menu items also on Return/Enter, as in Qt). A release outside cancels. AbstractButton exposes text, checkable, checked,
clicked, toggled, released, canceled and press_and_hold; toggled has no payload
and is user-interaction-only. Observe pressed through its property's signal.
`toggle()` flips `checked` as in Qt: also on a button that is not checkable,
without emitting toggled and without removing a binding on `checked`.
A click, Space and a tri-state cycle also keep a binding on `checked` or
`check_state`, and so does the CheckBox keeping `checked` and `check_state` in
step; the binding applies again when its sources change.
Button adds flat/highlighted; CheckBox and Switch are checkable by default.
A control's implicit height is the theme height (`control_height`, or
`small_control_height` for CheckBox, RadioButton and Switch) plus any extra
lines of a multi-line text, but at least the height of the text itself, so a
theme font taller than that height grows the control.
ToolButton is a Button for toolbars: like Qt's Basic style it draws a
half-transparent background that becomes opaque while pressed.
Button, ToolButton, MenuItem and TabButton also show `icon` (a grouped value like QML's
`icon`: `source`, `width`/`height` of 24, `color`, `cache`, `name`) arranged by
`display`; CheckBox, RadioButton and Switch ignore it, as in the Basic style:

```cpp
save->icon.source = "icons/save.png"; // scaled down, never up, to 24x24
save->display = circle::abstract_button::text_under_icon;
save->icon.color = 0xd04040;          // tint; transparent keeps image colours
```

Until assigned, `icon.color` follows the control's text colour. SVG icons need
Circle built against a Skia install with its SVG module (`CIRCLE_SVG`; see
`scripts/build_skia.sh`); otherwise an SVG source reports a resources
diagnostic like any unreadable file.
CheckBox also has `check_state` (unchecked/partially_checked/checked, with
`checked` true only when fully checked) and `tristate`, which makes clicks
cycle through the partial state.
RadioButton uses `auto_exclusive` by default. Checking it unchecks auto-exclusive
siblings outside a ButtonGroup. A radio button with `auto_exclusive = false`
can toggle off when it has no group. Members of a non-exclusive group can also
toggle off. An exclusive group or
auto-exclusive sibling that unchecks a button keeps a binding on its `checked`.

A `button_group` can enforce exclusivity across parents. With
`exclusive = false`, it reports a tristate `check_state`. The caller owns the buttons and
keeps the group alive while the buttons reference it.

```cpp
#include <circle/controls/button_group.hpp>

auto choices = view.content_item()->add<circle::button_group>();
first->attached<circle::button_group_attached>().group = choices;
choices->add_button(*second); // equivalent imperative form
choices->clicked += [](circle::abstract_button& b) { /* ... */ };
```

`checked_button` automatically follows the checked member in an exclusive group;
non-exclusive checking leaves it null. Assigning a member checks it and assigning
null in an exclusive group clears the selection.

TabBar is a `container`: content items have an order, `count`,
`current_index` and `current_item`. `add_item<T>()` creates an item the bar owns;
`add_item(existing)`/`insert_item()` only observe it. `remove_item()` destroys
owned items and detaches observed ones, while `take_item()` hands an owned item
back as a `ptr`. Clicking a tab or pressing Left/Right changes `current_index`
and emits `activated(index)`. `position = tab_bar::footer` moves the indicator
to the top edge. Tabs share the bar's width; their height is that of the
tallest tab (for example one with a multi-line title), which is also the bar's
implicit height.

```cpp
auto tabs = view.content_item()->add<circle::tab_bar>();
tabs->add_tab("General");                 // owned tab_button
auto custom = circle::make_ptr<circle::tab_button>();
custom->text = "Advanced";
tabs->add_item(custom);                   // observed; keep `custom` alive
tabs->current_index = 1;
```

ToolBar is a `pane` without padding for window headers and footers. Its `content_item()`
fills the bar; a single child, usually a `row_layout`, provides the implicit size. `position` is `header` by default.

```cpp
auto bar = view.content_item()->add<circle::tool_bar>();
auto row = bar->add<circle::row_layout>();
row->anchors.fill(bar->content_item());
auto open = row->add<circle::tool_button>();
open->text = "Open";
row->add<circle::tool_separator>();       // vertical by default
```

MenuBar shows one MenuBarItem per menu. `add_menu(title)` creates a menu the
bar owns; an existing menu passed to `add_menu()`/`insert_menu()` is only
observed. Pressing an item (or Alt with its mnemonic) opens the menu below it;
while one is open, hovering another item or Left/Right switches menus.

```cpp
auto bar = view.content_item()->add<circle::menu_bar>();
auto file = bar->add_menu("&File");     // Alt+F opens it
file->add_item("&Open")->triggered.connect([] { /* ... */ });
bar->add_menu("&Help")->add_item("About");
```

Slider and ProgressBar support from/to/value, including reversed ranges.
Slider defaults to `live = true` and `snap_mode = slider::no_snap`. Set
`slider::snap_always` to round to `step_size` while dragging or
`slider::snap_on_release` to round on release. With `live = false` the handle
moves during a drag and `value` is committed on release. Keyboard and wheel
steps still use `step_size`. The `moved` signal reports interactive motion.

ProgressBar supports determinate and
animated indeterminate display and read-only position/visual_position.
Clamping to the range (also when from/to change), keys, the wheel, the pointer
and increase()/decrease() change `value` without removing a binding on it; the
binding applies again when its sources change.
SpinBox is integer; DoubleSpinBox is a native floating-point extension. Both
have their arrows above each other at the right edge, as usual on a desktop, and are at least as tall as their editor, so a larger theme font raises them.
Like Slider, both keep a binding on `value` when they clamp it to the range or
step it (keys, buttons, wheel, increase()/decrease(), a committed edit).
`pane` puts padding and the window background behind its content, `frame` draws a
border instead, and `group_box` adds a title. A single child gives them their implicit
size; with several children set the size yourself. `padding` follows the theme until
you assign it. A pane keeps clicks from the items below it. `dial` is a round slider:
drag its handle around, or set `input_mode` to change the value by a straight drag.
`busy_indicator` turns
while `running` is true and keeps its place otherwise.

Give ComboBox its rows as a vector of strings in `model`, or connect a
`list_model<T>` with `set_model()` and say which text to show. The box then follows
the changes of that model:

```cpp
struct country { std::string name; int code; };
circle::trackable<circle::vector_model<country>> countries{load_countries()};

combo->set_model(countries, &country::name); // or a function returning the text
combo->activated += [&](int index) { select(countries->at(index).code); };
```

As in QML, inserting or removing rows does not move `current_index`, so another row
can become current; clearing the model sets it to -1. `find(text)` returns the index
of a text. `text_at(index)` returns an empty string
outside the model.

With `editable` the user can type. The box completes the text from its rows, and Return or
leaving the box selects the row with that text in any letter case. `edit_text` holds the
typed text, `accepted` reports Return and `validator` limits what can be typed:

```cpp
combo->editable = true;
combo->accepted += [&, combo] {
    if (combo->find(*combo->edit_text) < 0)
    {
        names->append(*combo->edit_text); // the new row becomes current
    }
};
```

A text without a row makes `current_index` -1 after Return. `highlighted_index` tracks the open popup's highlighted row
and returns to -1 on close. User navigation emits `highlighted(index)` and
committing a selection emits `activated(index)`.
Picking an item with the pointer or keys and opening or closing the list keep
bindings on `current_index` and `popup_open`; replacing the model selects the
first item, also without removing a binding on `current_index`.

As in QML, a Popup is not an item. It belongs to the item that created it with
`add<T>()` and shows a panel in the scene overlay, above clipped content. It is
missing from the parent's `children()`, takes no place in layouts and disappears
with its parent. Hiding the parent does not close it. A popup you create with
`make_ptr` needs a parent before it can be shown: call `set_parent(item)`.

```cpp
auto options = button->add<circle::popup>();
options->y = BIND_EQ(button->height); // relative to the parent
options->margins = 0;                 // keep it inside the window
options->add<circle::check_box>()->text = "Show hidden files";
button->clicked += [options]() mutable { options->open(); };
```

`x` and `y` are relative to the parent, and an open popup follows it. Assigning
them requests a position; reading returns the effective one. The request and its
binding survive, so the popup returns to it when the window grows.
`anchors.center_in()` accepts the parent or the scene's overlay; popups have no
other anchors. `open_at()` takes scene coordinates, and `open_below(item)` opens
below an item or above it when there is no room.

`margins` defaults to -1, which leaves the popup where you put it, even partly
outside the window. A value of at least 0 keeps that distance from the window
edges. `left_margin`, `top_margin`, `right_margin` and `bottom_margin` override
single edges. The same edges limit an implicit size; an explicit `width` or
`height` is never reduced. A Dialog, and any popup centered in the overlay,
always shrinks to fit. Defaults follow Qt: 0 for a Menu, 6 for a ToolTip and 6
above and below a ComboBox list. A Menu or list that does not fit scrolls.

Children go into `content_item`, inset by `padding` (the theme's
`horizontal_padding`) or by `left_padding`, `top_padding`, `right_padding` and
`bottom_padding`. `available_width` and `available_height` report the space
inside. Without an explicit size a popup takes the implicit size of its single
child plus the padding; with no or several children the content size is zero. In
a `CHILD` block of a popup, `parent` is the content item. Replacing
`content_item` observes the new item, as with Dialog parts.

Modal popups block background input; a press that closes a non-modal popup (a
Menu or the ComboBox list) still reaches the item below, as in Qt. Only a modal
popup blocks hover of the content below. `close_policy` chooses Escape and
press/release outside/outside-parent dismissal; release policies only act on
modal popups. `dim` initially follows modal. Escape reaches only a popup with
active focus: set `focus = true` to give it focus when it opens. Dialog, Menu
and Drawer do that by default. Focus is restored on close.

Enter/exit hold tracking references to native transitions. `opened` becomes
false when closing starts; `closed()` follows the exit transition. A `visible`
binding survives internal opening, closing and dismissal; it can request another
cycle after the source changes again. `visible` stays true through exit and
becomes false at its end.

Drawer slides in from a scene edge. Its `x` and `y` are scene coordinates.
Without an explicit size it takes the implicit size of its single child plus
the one-pixel edge line on its inner side, as in Qt; as there, the size along
the edge (the height of a left or right drawer) does not follow the window, so
bind it explicitly. `edge` defaults to `left_edge` and also accepts
`right_edge`, `top_edge` and `bottom_edge`. The drawer controls the slide
coordinate. Set the other coordinate to offset the drawer along the edge.
`position` is writable, clamped to 0–1, and changes throughout a slide or swipe.
`open()` and `close()` animate it to 1 and 0, respectively.

```cpp
auto cart = win.content_item()->add<circle::drawer>();
cart->edge = circle::drawer::right_edge;
cart->width = 320;
cart->height = BIND_EQ(win.height);
cart_button->clicked += [cart] { cart->open(); };
```

Drawer defaults to modal and dimmed. A mouse or touch swipe can start within
`drag_margin` (10 logical pixels) of the edge. A value of zero or less disables
edge opening. Swipe an open drawer toward its edge to close it. Escape and a
release outside the drawer within the dimmed strip also close it by default.
`interactive = false` disables gestures and automatic dismissal.

Dialog defaults to modeless with no standard buttons. Configure standard_buttons,
query standard_button(), and observe accepted/rejected or integer result codes.
Its default footer is a DialogButtonBox; role signals include acceptance,
rejection, apply, discard, help and reset. Default header/footer/content are
dialog-owned, but custom replacements are only observed: keep an external ptr.
Its implicit size fits the header, footer and content, as in Qt. In a smaller
window the dialog shrinks and the content gives way to the header and footer.
A single child
of the default `content_item` provides the content size; a replacement content
item provides its own implicit size.
DialogButtonBox is a `container`: standard buttons are owned entries ordered
ahead of custom ones, and `add_item(existing_button)` adds an observed custom
button whose role comes from
`attached<circle::dialog_button_box_attached>().button_role`. Every button
gets the height of the tallest one (at least `control_height`), which is also
the box's implicit height.

Menu owns keyboard-navigable MenuItems; each item's triggered() activates it.
A `menu_separator` draws a line between them. It and other items you add are rows too:
`count` and `item_at(index)` include them, but keys and hovering skip them.
`menu_item_at(index)` returns a MenuItem or null for another row.
Items keep their heights (by default at least `popup_item_height`; a multi-line
item is taller) and the menu's implicit height is their sum. A menu taller than
the window scrolls, also to the item selected with the keyboard.
A menu is as wide as the theme's `menu_width` (200) unless `width` is set, and
longer labels end with an ellipsis.
Shortcuts never take that room from a long label: they widen the menu instead.
As in Qt Quick, an opened menu has no current item: Down selects the first
enabled item, and Up/Down skip disabled items without wrapping.
Keyboard and hover navigation keep a binding on `current_index`.
As in Qt Quick, a menu whose `cascade` is true resets `current_index` to -1
when it closes; a non-cascading menu replaced by its submenu keeps it.

Use `add_menu()` or `insert_menu()` to add a submenu. The parent observes the
submenu, so keep its owning pointer alive.

```cpp
auto context = win.content_item()->add<circle::menu>();
auto sort = circle::make_ptr<circle::menu>();
sort->title = "Sort by";
sort->add_item("Name")->triggered += [&] { sort_by_name(); };
context->add_menu(sort);
```

`menu_at(index)` looks up a submenu by its row index among all menu entries.
`take_menu(index)` detaches and returns the observed submenu.
`remove_menu(menu)` also detaches it. Each generated `menu_item` exposes its
containing `menu` and represented `sub_menu` as read-only properties.

Cascading menus open beside the selected row after a short hover delay or on
Right, Space, Return or click. Left returns to the parent. Set `cascade` to
false to show one menu at a time. `overlap` controls the horizontal overlap
when cascading. Selecting a command or calling `dismiss()` closes the menu
hierarchy. `close()` closes the current menu and its descendants.

ToolTip supports text/delay/timeout/visible and show/hide, with delay 0 and timeout
-1 defaults. Its implicit size fits the text: the widest line and every
line of a multi-line text, which starts at the left padding like Qt's
left-aligned tool tip text. `item::attached<tool_tip_attached>()` uses one shared popup per scene;
owner redraws and text updates do not restart its delay or timeout. Attached
`visible` reflects the popup's actual visibility, including the delay, without
removing a visibility binding when it times out. `show()` uses the configured
timeout when no nonnegative duration is supplied; attached `show()` overrides
the displayed text and duration without changing that owner's configured
properties. A local tooltip also honors delay for a `visible` binding and
inherited `open()`, and `close()` cancels a pending delayed show.
Changing an open tooltip's timeout restarts the deadline, or
cancels it for a nonpositive value. Its timeout starts after the enter transition.
As in Qt, an attached tooltip is centered above its owner, flips below when
there is no room and stays 6 px inside the window. Longer text wraps.
Attached ScrollIndicator references bind to Flickable
size/position/activity; keep indicator owners alive. Offset changes activate
attached indicators for 200 ms. Once activated, they remain active while the
Flickable is moving and deactivate when movement ends.
ScrollBar is interactive; ScrollIndicator is not. ScrollArea composes scrollbars
and content attachment. Hover and press update ScrollBar `active` without
removing a binding on it. Unlike Qt, a ScrollArea's bars do not become active
while its content moves.

### File dialogs

`file_dialog` and `folder_dialog` show the dialogs of the operating system. They do not
block; `accepted` or `rejected` follows:

```cpp
auto open_image = view.content_item()->add<circle::file_dialog>();
open_image->name_filters =
    std::vector<std::string>{"Images (*.png *.jpg)", "All files (*)"};
open_image->accepted += [open_image] { load(*open_image->selected_file); };
button->clicked += [open_image] { open_image->open(); };
```

`file_mode` picks `open_file`, `open_files` (see `selected_files`) or `save_file`; assign
`selected_file` before `open()` to suggest a name. Paths are UTF-8 strings. On Linux the
dialog comes from the desktop portal or Zenity. Browsers have none, so the dialog is
rejected with a diagnostic. An embedding host provides
`platform_services::show_file_dialog`.

## Accessibility

Every scene exposes a backend-neutral semantic tree. `scene::accessibility_tree()`
returns an `accessible_node` rooted at a pane covering the scene; each node has
a role, name, description, value, state and action flags, logical scene bounds
and children. Invisible items are skipped, and items without a role are
flattened: their children attach to the nearest described ancestor.

Controls describe themselves: buttons, check boxes, radio buttons, tabs, menu
items, sliders, spin boxes, combo boxes, progress bars, scroll bars, editors,
group boxes, popups, dialogs, menus, tool tips, tab bars, separators, ListViews
and Text items report their QML role, label and value. TextField/TextArea use
their placeholder as the description, and password fields hide their value.
Override or hide semantics with the attached `accessible` object, as with QML
`Accessible`:

```cpp
#include <circle/accessibility.hpp>

auto& logo = icon->attached<circle::accessible>();
logo.role = circle::accessible_role::graphic;
logo.name = "Company logo";
decoration->attached<circle::accessible>().ignored = true; // children stay
```

`scene::perform_accessibility_action(item, action)` performs `press`, `toggle`,
`increase`, `decrease`, `set_focus` and `show_menu` on enabled, visible items.
Custom items override `item::describe_accessibility()` (call the base first to
keep focus state) and `item::perform_accessibility_action()`.

A platform bridge implements `accessibility_adapter` and registers with
`scene::set_accessibility_adapter()` (non-owning). The scene calls
`tree_changed()` at most once per presented frame after semantic or visual
changes, `focus_changed()` whenever active focus moves, and `detached()` on
replacement or scene destruction. Headless tests can use a recording adapter.

WebAssembly windows install a built-in adapter that mirrors the tree into a
visually hidden ARIA DOM subtree owned by the canvas (`aria-owns`), with
`aria-activedescendant` following active focus. Browser accessibility APIs and
screen readers read it, and activating or focusing a mirrored element performs
the corresponding scene action. Arrow keys on a mirrored slider or spin box step it.
Tables and trees become grids of rows and cells, and inside of a focused one
`aria-activedescendant` names the current cell. Lists have an item for each row in view,
in which controls stay usable, and an open combo box is a list box. Native desktop windows do not yet bridge to
AT-SPI, UI Automation or NSAccessibility; register an adapter for those hosts.

## Background work

`runtime::run_in_background(work, completion)` runs `work` on a shared worker
thread and `completion` later on the runtime's owner thread, from `advance()`.
Work must not touch items or properties; hand results over through captured
shared state. The returned `task_handle` cancels the completion (work can poll
`task_cancellation::requested()` to stop early). Exceptions thrown by work are
reported through the diagnostics handler. A runtime destroyed first never runs
pending completions. Single-threaded WebAssembly runs the work on the owner
thread during the next `advance()`.

```cpp
auto result = std::make_shared<std::string>();
runtime.run_in_background(
    [result](const circle::task_cancellation&) { *result = load_report(); },
    [result, label] { label->text = *result; });
```

`runtime::post(task)` calls `task` on the owner thread during a later `advance()`. It is
the one member that any thread may call, so your own threads and library callbacks
can hand results to the interface:

```cpp
circle::property<std::string> status; // outlives the socket
socket.on_message([&runtime, &status](std::string message) {
    runtime.post([&status, message = std::move(message)] { status = message; });
});
```

Do not copy `ptr` or `tracking_ptr` values on another thread. If a thread may outlive
the runtime, give it the function returned by `runtime::poster()`, which drops the
tasks once the runtime is gone.

## Timing and animation

Timer runs on its runtime clock, not an SDL timer thread. Configure interval
(milliseconds), repeat and triggered_on_start. As in QML, `running` controls the
timer: assigning it starts or stops scheduling, start() does nothing while
running, restart() always begins a new interval (firing triggered_on_start
again) and changing interval or repeat restarts a running timer. A runtime without a window is sufficient. Repeating backlog
is coalesced and interval has a one-millisecond minimum.

### Numeric and grouped playback

NumberAnimation interpolates `property<unit>`. Keep it and its target alive.
Configure from/to, duration, easing and loops; start()/stop() and writable running
control playback. Unset from is NaN and reads the current target at start;
explicit from = 0 is not unset.

```cpp
#include <circle/number_animation.hpp>
#include <circle/parallel_animation.hpp>
#include <circle/sequential_animation.hpp>

circle::sequential_animation sequence;
auto fade = sequence.add<circle::number_animation>(panel->opacity);
fade->from = 0;
fade->to = 1;
fade->duration = 150;

auto together = sequence.add<circle::parallel_animation>();
auto grow = together->add<circle::number_animation>(panel->scale);
grow->to = 1.2f;
grow->duration = 200;
auto move = together->add<circle::number_animation>(panel->x);
move->to = 100;
move->duration = 300;
sequence.start();
```

Groups own children added through `add<T>()` or an owning `ptr<animation>`. Inspect
animations() and clear() only while stopped. Nested groups use one top-level
clock. Sequential playback carries unused time into the next child; parallel
playback waits for the longest child. Do not independently start grouped children.

Loops default to 1; negative means infinite. With zero loops, a top-level
animation keeps `running=true` without assigning the target, registering a clock
tick or emitting `finished`; stop it explicitly before starting another run.
A zero-loop child is skipped within its group. Empty groups with nonzero loops
finish immediately. Instantaneous infinite
groups are bounded to one repetition per tick. Target destruction or stopping
a child cancels its group on the next advancement. Stop/destruction does not
emit finished; natural completion does. Runtime and driver must outlive playback.

Use NumberAnimation on scale/opacity just as on other numeric properties.
Intermediate values are observable on the owner thread.

### PropertyAnimation, ColorAnimation and PauseAnimation

`property_animation<T>` animates a `property<T>` through `easing`; an unset `from`
starts at the current value. Your own type only needs `a + b` and `a * float`:

```cpp
#include <circle/property_animation.hpp>

struct camera
{
    float x{}, y{}, zoom{1};
    friend camera operator+(camera a, camera b)
    {
        return {a.x + b.x, a.y + b.y, a.zoom + b.zoom};
    }
    friend camera operator*(camera a, float b)
    {
        return {a.x * b, a.y * b, a.zoom * b};
    }
};
```

Integers (rounded), `double`, `color`, `point`, `size` and `rect` work too.
`color_animation` is `property_animation<color>` and blends channel by channel
(sRGB, alpha included). Use `number_animation` for `property<unit>`.

Where such operators make no sense or the type is not yours, specialize
`circle::interpolator` instead:

```cpp
template <>
struct circle::interpolator<library::pose>
{
    library::pose operator()(const library::pose& from, const library::pose& to,
                             float progress) const
    {
        return library::slerp(from, to, progress);
    }
};
```

A type that cannot be blended is a compile error at the place that animates it.
`pause_animation` only waits `duration` milliseconds, which is useful inside a
sequential group:

```cpp
#include <circle/color_animation.hpp>

auto steps = circle::make_ptr<circle::sequential_animation>();
steps->add<circle::pause_animation>()->duration = 200;
auto fade = steps->add<circle::color_animation>(panel->color);
fade->to = circle::color{0x2060c0};
steps->start();
```

### PropertyAction

`property_action<T>` assigns an arbitrary typed property immediately when its
step begins. An animation with `duration = 0` also ends inside `start()`, but as a
step of a group it takes one millisecond.

```cpp
#include <circle/property_action.hpp>

// Configure this step before sequence.start(), while the group is stopped.
auto show = sequence.add<circle::property_action<bool>>(panel->visible);
show->value = true;
```

A standalone action needs no runtime and emits finished synchronously on success.
Loops zero skips its assignment, keeping a standalone action running until stopped;
use the containing group's loops for repeated assignments.
Assignment removes a binding and does not bypass Behavior or restore prior state.
Target moves are tracked; destruction or interruption cancels completion.

### Behavior

Behavior automatically animates assignments and binding updates of a property while
keeping the binding installed:

```cpp
#include <circle/behavior.hpp>

auto animator = circle::make_ptr<circle::number_animation>();
animator->duration = 250;
animator->easing = circle::easing::linear;
auto& motion = panel->behavior_on(panel->width, std::move(animator));

panel->width = 300;
motion.enabled = false; // settle at the latest requested value
```

It works for any type `property_animation<T>` supports, also your own structures:

```cpp
auto fade = circle::make_ptr<circle::color_animation>();
fade->duration = 150;
button_background->behavior_on(button_background->color, std::move(fade));

auto glide = circle::make_ptr<circle::property_animation<camera>>();
map->behavior_on(map->view, std::move(glide)); // property<camera> view
```

The receiving object owns the `behavior<T>`, which owns the exact supplied
animation: a `number_animation` for `property<unit>` and a `property_animation<T>`
otherwise, not a group. The animation must be non-null, stopped and untargeted at
attachment; one controller can intercept a property. A themed property, such as the
color of a Label, keeps following the theme and animates the change.
A type without `operator==` restarts the animation on every assignment.

Configure duration/easing/loops through animation(); do not manually target,
start, stop, bind running or edit from/to on the attached animator.
Read running()/target_value() to observe playback. New requests retarget from
the current sample; a repeated target does not restart. Disabling, non-positive
duration or detach() settles at the latest goal. Detach preserves source bindings.
Ordinary assignment still removes a binding; replacing the binding keeps Behavior.

Attachment does not animate the initial value. Destruction cancels without final
publication or finished; the controlled property may die before the object storing
Behavior. Callbacks may retarget, stop or destroy playback without stale samples
or completion events. New driver registrations first advance on the next tick.

### Popup, ListView, StackView and positioner transitions

`transition` is a typed numeric specification, separate from animation groups.
Retain its owner while assigned to Popup enter/exit, ListView add_transition/
displaced, StackView push/pop/replace enter/exit or positioner
populate/add/move transitions. For example, `transition::animate(&item::opacity, 0.f, 1.f, 150)`
adds a specification; multiple specifications play in parallel.

Transitions preserve bindings. Opacity and scale are temporary and restore their
original or latest requested value on completion/cancellation. Other properties
retain endpoints unless a newer value was requested. Transitions temporarily take
precedence over Behavior and release it afterwards, even if Behavior was detached
or removed mid-playback. ListView geometry changes retarget active playback from
current delegate positions. This is not a general state/transition engine.

StackView runs `push_enter`/`push_exit`, `pop_enter`/`pop_exit` and
`replace_enter`/`replace_exit`; the outgoing page stays visible (a popped page
stays attached even though `pop()` already returned it) until its exit
finishes, `busy` is true meanwhile, and a new operation finishes running
transitions first. Pages on the stack follow the view size; a popped or
replaced page keeps its size while it exits. Row, Column, Grid and Flow run `populate_transition` for the
children present at their first positioning, `add_transition` for later
children and `move_transition` from the previous position of children that
moved:

```cpp
auto slide = circle::make_ptr<circle::transition>();
slide->animate(&circle::item::x, {}, {}, 150, circle::easing::out_cubic);
row->move_transition = slide;   // keep `slide` alive
```

## Layers, effects and shaders

Layer capture draws an item's local content and descendants into a transparent
texture. Root position/rotation/scale/opacity/visibility are presentation state
outside that capture; child presentation remains inside it. This gives group
opacity, unlike ordinary overlapping non-layered children.

`item.layer` exposes enabled/live/smooth/source_rect/texture_size/effect.
An empty source_rect uses item bounds; it is expressed in logical coordinates.
Texture size is physical pixels; zero dimensions use logical size times DPR.
A frozen layer (`live = false`) updates only after schedule_update(), except
when configuration, DPR or device changes invalidate the snapshot.

`shader_effect_source` adds source_item, hide_source, recursive and
scheduled_update_completed. With live=false, source_rect and texture_size changes
stay pending until schedule_update() or live=true; the cached texture keeps its
previous pixels, bounds and resolution. The first successful capture and each
explicit scheduled update emit scheduled_update_completed. Configuration and
live changes alone do not emit it. Hide_source suppresses ordinary source painting
without disabling hit-testing. Capturing an invisible or zero-opacity root works;
displaying its snapshot does not forward input. Recursive reads sample the last
completed image (transparent initially); live feedback uses a 16 ms runtime timer.

### Built-in effects

| Effect | Main API and behavior |
| --- | --- |
| `rectangular_shadow` | Source-free rounded-rectangle shadow: color, blur, spread, radius, offset_x/y. |
| `rectangular_glow` | Source-free halo: color, glow_radius, spread, corner_radius (initially follows glow_radius). |
| `glow` | Arbitrary-alpha source, color, radius, spread, transparent_border; paints original source above the glow. |
| `inner_shadow` | Source, color, radius, spread, horizontal/vertical_offset; preserves source alpha. |
| `drop_shadow` | Source, radius, samples, color, spread, offsets, transparent_border; radius initially follows samples / 2. |
| `opacity_mask` | Source multiplied by mask_source alpha, optionally invert. |
| `radial_gradient` | Elliptical gradient, offsets, horizontal/vertical_radius, angle and optional source-alpha mask. |
| `conical_gradient` | Gradient, clockwise angle from the top, offsets and optional source-alpha mask. |
| `multi_effect` | Source-based blur, shadow, color adjustment and thresholded masking. |

Effects do not hide their source automatically, and visual overflow does not
expand layout bounds. Keep the source visible for an intentional second copy,
set its opacity to zero to preserve input, or use hide_source.
Radial/conical gradients use the source only as an alpha mask, not as visible
content; null source fills the whole item. Radial radii initially follow width/
height, so the default item edge lies at stop 0.5. Gradient orientation is ignored
by these effects. They are visual items, not ShapePath gradient value types.

Compatibility cached properties do not allocate a second cache. Skia selects blur
kernels; pixels are not a promise of another renderer's exact kernel.
InnerShadow intentionally has no samples/fast/cached switches.

MultiEffect groups:

| Area | Members |
| --- | --- |
| Source/bounds | source, auto_padding_enabled, padding_rect, read-only item_rect/has_proxy_source |
| Blur | blur_enabled, blur, blur_max, blur_multiplier |
| Shadow | shadow_enabled, shadow_color, shadow_opacity, shadow_blur, shadow_horizontal/vertical_offset, shadow_scale |
| Color | brightness, contrast, saturation, colorization, colorization_color |
| Mask | mask_enabled, mask_source, mask_threshold_min/max, mask_spread_at_min/max, mask_inverted |

Padding_rect stores left/top/right/bottom margins in x/y/width/height, not a
normal rectangle. Auto-padding is blur_max * (1 + blur_multiplier) per side when
blur/shadow is enabled; it does not include shadow offsets or scale. Add manual
padding where needed. Ancestor clipping can still clip the result.

```cpp
auto effect = circle::make_ptr<circle::multi_effect>();
effect->shadow_enabled = true;
effect->shadow_vertical_offset = 4;
panel->layer.enabled = true;
panel->layer.effect = effect; // retain this owning ptr
```

Layer.effect currently accepts MultiEffect only. An attached effect uses the
layer's implicit raw source, not its own source/geometry/visibility/opacity.
Destroying it restores plain composition. Another consumer of the layer receives
the raw capture, not the attached effect output. Consumers requesting different
capture padding may reconfigure a shared layer; use explicit separate sources
when those configurations conflict.

### Native SkSL shaders

ShaderEffect loads a local SkSL fragment file through fragment_shader.
Blending defaults true; status (uncompiled/compiled/error) and log are observable.
It works on raster and Ganesh and requires premultiplied output.

`set_uniform(name, values)` accepts float scalar/vector/matrix values;
the color overload supplies premultiplied RGBA. `bind_uniform(name, property)`
tracks a scalar property; explicit assignment replaces the binding.
Unknown names, wrong sizes and integer uniforms report diagnostics.

`set_sampler(name, item)` observes and captures an item, stretched to effect
dimensions in logical local pixels. Missing/cyclic inputs are transparent.
Optional qt_Size receives item width/height; optional qt_Opacity receives
inherited presentation opacity. If absent, Circle applies opacity to output.

```cpp
auto shader = view.content_item()->add<circle::shader_effect>();
shader->anchors.fill(panel);
shader->fragment_shader = "effects/tint.sksl";
shader->set_sampler("source", panel);
circle::property<float> amount{.5f}; // retain for the binding's lifetime
shader->bind_uniform("amount", amount);
```

Shader files are application assets: copy/install/preload them alongside the
program. There is no Qt shader-package loader or custom vertex-shader stage.

## Windows and platform behavior

`application::application_state` reports Qt's application state: suspended
and inactive on mobile background transitions, inactive when no window has
keyboard focus. Entering the background cancels active pointer sequences, and a
low-memory warning clears `runtime::images()`.

`window::title` is an observable UTF-8 string and defaults to empty. Set it
before calling `show()` or change it while the window is open:

```cpp
circle::window view{800, 600};
view.title = "My application";
view.show();
```

`window::visibility` starts at `window_visibility::hidden`. Assign
`windowed`, `minimized`, `maximized`, or `full_screen`, or call
`show_normal()`, `show_minimized()`, `show_maximized()`, or
`show_full_screen()`. Use `hide()` to hide the window. Assigning
`automatic_visibility` is equivalent to calling `show()`.
The property reports the state SDL has applied, including changes made
through system controls. Some backends apply requests asynchronously.

The close button of a window and `window::close()` emit `closing`, then hide the
window. Reject the event to keep it open, for example until the user saves:

```cpp
view.closing += [&](circle::close_event& request) {
    request.accepted = !*document->modified;
};
```

Closing or destroying the last visible window ends `application::exec()`; set
`application::quit_on_last_window_closed` to `false` to keep running, and connect to
`last_window_closed` to be told. `application::quit()` first closes the windows that
are still open, so a rejected `closing` cancels it.

`window::flags` is a writable mask. Combine
`window_flags::frameless_window_hint`,
`window_flags::window_stays_on_top_hint`, and
`window_flags::window_does_not_accept_focus` with `|`.
`window_flags::fixed_size` is a Circle extension that disables interactive
resizing. The default `window_flags::window` is a decorated, resizable window.
Pass the mask to the constructor to set the initial flags. After an assignment,
the property reflects the flags reported by SDL. Backend support can vary.

`window::minimum_width` and `window::minimum_height` bound interactive
resizing. They default to 0, negative values are stored as 0, and setting one
larger than the current size grows the window to it. The window never derives
a minimum from its content, so give it one when a layout must not be squeezed:

```cpp
view.minimum_width = 640;
view.minimum_height = 480;
```

For custom title bars, install a draggable-region predicate before input arrives:

```cpp
circle::window view{800, 600, circle::window_flags::frameless_window_hint};
bool supported = view.set_system_move_hit_test([](circle::point p) {
    return p.y >= 0 && p.y < 32 && p.x >= 0 && p.x < 700;
});
```

Exclude interactive controls. The predicate receives window-local logical
coordinates; keep it fast, non-mutating and do not outlive captured references.
An empty predicate removes it. Unsupported backends return false; registration
failure restores the previous predicate.

This is the Wayland path: SDL supplies the compositor's input serial.
Direct start_system_move() is supported on X11, Windows and Cocoa but returns
false on Wayland, dummy and browser hosts. Do not combine direct move requests
with hit-tested draggable regions. A successful direct move cancels Circle's
pointer sequence, including a currently executing press callback.

Window.screen is an observable, read-only group with display geometry, usable/
virtual desktop, name, orientation and scale. Portable SDL lacks hardware
identity and physical DPI: identity strings stay empty and density is estimated.
Window diagnostics expose renderer_name()/hardware_accelerated().
Scene.frame_rendered means a normal target submission completed, not necessarily
that the display scanned it out.

`snapshot()` is observational: it renders without consuming a pending frame or
emitting frame_rendered. CPU export requires explicit texture.read_pixels().
Native window snapshots use the active backend; offscreen scene snapshots are
CPU-backed. Readback is not part of normal GPU presentation.

Circle contains four Roboto fonts for systems without fonts of their own, above all
browsers. Set the CMake option `CIRCLE_BUNDLED_FONTS` to `upright` to leave out the
italics, which makes a browser download about 0.19 MB smaller, or to `none` (0.37 MB).
Text in a font without italics leans its upright letters instead. With `none`, a browser
shows no text until the application adds a font:

```cpp
circle::application app;
app.fonts().add_memory(my_font_data, my_font_size); // before creating the window
```

The data has to outlive the application. An added font is used by its name in
`font.family`, and for all text that has no family where the system offers no font.

Browser applications have one canvas/window. Their exec() hands control to RAF
and does not return; main's locals are not destroyed on quit. Popups/dialogs are
in-window overlays. See [WebAssembly instructions](../README.md#webassembly-emscripten).

## Plugins in shared libraries

A program can load shared libraries (`.so`, `.dylib` or `.dll`) that add items to its own
scene. Items, bindings, signals and `dynamic_cast` work across the border, because it is
one process with one Circle. The library exports a function that adds its part:

```cpp
#if defined(_WIN32)
#    define PLUGIN_EXPORT extern "C" __declspec(dllexport)
#else
#    define PLUGIN_EXPORT extern "C" __attribute__((visibility("default")))
#endif

// In the library:
PLUGIN_EXPORT void add_part(circle::item& parent)
{
    parent.add<my_panel>();
}

// In the program, with the address from dlsym() or GetProcAddress():
add_part(*window.content_item());
```

Conditions:

- **One shared Circle.** The program and every library link `circle::core` dynamically and
  load the same copy of it. A second copy, for example linked statically into the program,
  has its own state, and the two do not see each other's runtime.
- **The same headers.** All are compiled against the same Circle version with compatible
  compilers and the same C++ standard library. Circle does not check this when a library is
  loaded, so a mismatch shows up as undefined behavior. Let the library export its
  `circle::header_version` (from `circle/version.hpp`) and compare it with
  `circle::library_version()` before calling anything else.
- **Loaded longer than the scene.** Do not unload a library before the scene and every
  object that it connected to are destroyed. Removing its items first is not enough: a
  signal or property of the program can keep code of the library that used it first. The
  simplest way is never to unload.
- **The owner thread.** The library touches items only on the thread of the scene, like the
  program.

Debug and release builds can be mixed, for example a library with assertions in a release
program. The exception is the debug runtime of MSVC (`/MDd`), which has another layout of
`std::string` and `std::vector` and a heap of its own: use the same runtime library
everywhere. To debug one part of a release program, build it with `/Od /Zi` and `/MD`. The
static runtimes (`/MT`) do not work for this either. In the same way `_GLIBCXX_DEBUG`, which
changes the containers of libstdc++, has to be on or off everywhere.

Browser builds link Circle statically and cannot load libraries this way.

A library that should be independent, and may be unloaded earlier, gets a scene of its own in
an [`embedded_view`](external-framework-integration.md#recommended-frame-driven-facade).

## Examples and further reading

- [Interactive demo](../examples/demo/README.md): text/images, layout, DSL,
  pointer gestures, animation groups/actions, overlays, lists, Loader,
  effects, shaders and window operations.
- [Gallery](../examples/gallery/gallery.cpp): every control with its properties to change and
  the code for what is shown.
- [Controls example](../examples/controls/controls.cpp) and
  [text editor](../examples/text-editor/text_editor.cpp).
- [Git history](../examples/git-log/git_log.cpp): a long list that draws a graph with a
  canvas in each row, filled from a background thread.
- [Markdown reader](../examples/markdown/markdown.cpp): documents with a table of contents
  and working links, shown by the experimental `markdown_view`.
- [Standalone installed-package consumer](../examples/standalone-app/README.md).
- [External integration](external-framework-integration.md) for embedded_view,
  CPU buffers, borrowed GL contexts, event translation and shutdown.
- [QML guide](qml-guide.md), [Architecture](architecture.md) and
  [Roadmap](roadmap.md) address migration, implementation and future work.

For a reproducible raster/GPU image of the same effects scene:

```sh
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy \
    build/debug/examples/experiments/circle-experiments --snapshot /tmp/circle-raster.png
CIRCLE_RENDERER=opengl \
    build/debug/examples/experiments/circle-experiments --snapshot /tmp/circle-gpu.png
```

The GPU command requires a display and a working GL backend. A visual comparison
does not establish pixel-identical blur kernels or hardware acceleration.
