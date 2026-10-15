# QML usage coverage and implementation plan

Cross-subsystem priorities and delivery gates are defined in
[engine-roadmap.md](engine-roadmap.md). This document remains the detailed API
coverage inventory; it does not override the roadmap's dependency order.

Inventory reconciled with the current public headers after the Qt Quick
compatibility updates. See [the implementation log](qml-port-api-work.md) and
[the compatibility inventory](qml-port-remaining-gaps.md) for the completed scope
and the remaining gaps, respectively. A usable native adapter is not a promise
of source-compatible QML or complete Qt semantics.

## Scope and compatibility rule

This inventory compares Circle with Qt Quick. Circle targets the Qt 6 API
shape translated to lowercase C++ type names and `snake_case` members.
A native C++ mechanism counts
as functional coverage when a standalone QML object would only wrap language
features, but it is marked partial when source-level QML compatibility is not
available.

Qt 5 `QtGraphicalEffects` is not a first-class Qt 6 module. Qt 6 applications
normally use `QtQuick.Effects.MultiEffect`; compatibility types live in
`Qt5Compat.GraphicalEffects`. Circle should therefore extend `multi_effect`
first and add legacy-shaped adapters only where Qt-compatible
object APIs are useful.

Legend: **ready** means a usable direct or deliberately native equivalent;
**partial** means the main capability exists but the QML contract is incomplete;
**missing** means no suitable public equivalent exists.

## Coverage inventory

### QtQuick and QtQml

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Item | `item` | **partial**: core tree, geometry, anchors, focus, transforms and layer exist; many attached and read-only Qt properties do not. |
| Rectangle | `rectangle` | **ready** for the used visual primitive subset. |
| Image | `image` | **partial**: all seven fill modes, alignment and read-only painted sizes exist; loading remains synchronous, without the full async/cache/status API. |
| BorderImage | `border_image` | **partial**: nine-slice source, per-axis `stretch`/`repeat`/`round` tiling and synchronous loading exist; async/cache/mirror/status/progress do not, matching `image`'s gaps. |
| Text | `text` (alias of `text_item`) | **partial**: `text`, alignment, fitting/minimum sizes, styles and Unicode capitalization exist; `value` is a compatibility alias. Rich text and the full shaped text stack remain outside this subset. |
| TextInput | `text_input` | **partial**: QML member names and UTF-16 positions, selection, mouse/word selection, clipboard, undo, all echo modes, maximum length, alignment, padding, auto-scroll and the `accepted`/`editing_finished`/`text_edited` signals exist; validators, input masks, `wrap_mode`, overwrite mode and cursor delegates do not. |
| TextEdit | `text_edit` | **partial**: plain-text multi-line editing shares the TextInput editing model and adds the four wrap modes, tab stops, line navigation, `line_count`, `select_by_keyboard` and `append()`; rich text, `text_margin`, overwrite mode, cursor delegates and `TextEdit.flickable` do not exist. |
| MouseArea | `mouse_area` | **partial**: press/click/release/hold/double-click/motion payloads, wheel, cancellation and the drag group exist; accepted-button masks and the full QML propagation/hover API remain incomplete. |
| Flickable | `flickable` | **partial**: scrolling and clipping exist; bounds behavior, velocity/flick physics and transform-correct deltas remain gaps. |
| Row, Column | `row`, `column` | **ready** for basic positioner behavior; transition and RTL APIs are missing. |
| Grid | `grid` | **partial**: Qt 6 row/column flow, spacing and geometry behavior exist; alignment, RTL and positioner transitions remain. |
| Flow | `flow` | **partial**: Qt 6 flow direction, wrapping, spacing and padding exist; RTL and positioner transitions remain. |
| Repeater | `repeater<T>` / `CHILDREN` | **ready** as a typed native equivalent. |
| Loader | `loader`, or `ptr<item>` and ordinary C++ control flow | **partial**: the added native factory adapter owns/replaces items, exposes status/progress and defers asynchronous creation to polish. No QML URL loading, interpreter or worker-thread incubation; a wrapper is not required for native dynamic construction. |
| Timer | `timer` | **ready** for the ordinary timer subset. |
| ListView | `list_view<T>` | **partial**: typed model, delegate recycling, two orientations and native `add`/`displaced` transitions exist; highlight, sections, current item and broader view API do not. |
| ListModel, ListElement | `list_model<T>`, `vector_model<T>` | **ready** as typed native model/row values; no runtime declarative `ListElement` object. |
| Gradient, GradientStop | `gradient`, `gradient_stop` | **ready** as value types for linear rectangle gradients; object-list mutation API is not QML-shaped. |
| Component | `COMPONENT` macros, C++ types/lambdas, `component` factory | **ready** as native construction; `component` is an optional owned-item factory used by `loader`, not a QML document/compiler. |
| Connections | `signal::connect` | **ready** as the native C++ mechanism; no standalone compatibility type. |
| QtObject | `object` | **ready** as the non-visual base object. |
| qsTr / tr / translation catalogs | application language/dictionary bindings | **partial** temporary native workaround; library catalogs, language switching service and built-in localization are planned, not implemented. |
| Keys | `item::key_pressed`, `key_released` | **partial**: basic focused-key routing exists; attached priority/forwarding API does not. |
| Font | `font` | **ready** as a value object for the supported text stack. |
| Easing | `easing_curve`, `easing` | **ready** for current number animation curves. |
| Animation, NumberAnimation | `animation`, `number_animation` | **partial**: common playback/ownership interface and numeric animation exist; paused/direction/current-time and general property lookup are not supplied. |
| Behavior | `object::behavior_on()` / `behavior` | **ready** for numeric `property<unit>` changes and bindings with an owned `number_animation`; arbitrary property types/animation groups are not supported. |
| SequentialAnimation, ParallelAnimation | `sequential_animation`, `parallel_animation` | **ready** for native owned/nested groups, loops, cancellation and time propagation; see animations.md for the implemented subset. |
| PropertyAction | `property_action<T>` | **ready** for immediate typed assignments in groups or standalone. |
| AnchorAnimation | none | **missing**; outside the current implemented animation subset. |
| OpacityAnimator, ScaleAnimator | `number_animation` on opacity/scale | **partial** deliberate substitute: intermediate reactive values update on the owner thread, not Qt's render-thread-only Animator semantics. Separate types are not implemented by design. |
| State, PropertyChanges, AnchorChanges | explicit native bindings/control flow | **partial** native equivalent by choice: value selection is covered; automatic state restoration, transactional changes and anchor rollback are not implemented. |
| Transition | `transition` | **partial**: typed numeric targets and parallel playback for Popup/ListView exist; no QML state matching or reversible changes. Native animation groups are separate, not children of this transition adapter. |
| ShaderEffect | `shader_effect` | **partial**: native SkSL fragment shaders, reactive uniforms and texture inputs work on raster/Ganesh; no Qt `.qsb` packages or custom vertex shaders. |
| Shortcut | `shortcut` | **partial**: window/application contexts, text chords, alternatives, auto-repeat and ambiguity work; StandardKey, multi-stroke sequences and native text translation are missing. |
| TapHandler | `tap_handler` | **partial**: passive/exclusive gesture policies, mouse button and modifier filters, point/press/tap state, multi-tap and long press work; device filters, per-frame `time_held` and `exclusive_signals` are missing. |
| DragHandler | `drag_handler` | **partial**: mouse threshold recognition, exclusive grabbing, target/null translations, axis constraints and snap modes work; multi-point/device filters and velocity remain missing. Attached `Drag` and `DropArea` exist as separate data-transfer APIs, including incoming external drops. |

### QtQuick.Controls

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| AbstractButton, Button | `abstract_button`, `button` | **partial**: release/cancel/hold signals and inherited `focus_reason` exist; full button-group and remaining control contracts are not complete. |
| Label | `label` | **ready** for the supported text and themed-label subset, including the `text` property. |
| Popup | `popup` | **partial**: overlay, modality, focus restoration, close policy, dim and numeric enter/exit transitions exist; requested versus active focus remains unresolved. |
| Dialog, DialogButtonBox | `dialog`, `dialog_button_box` | **partial**: standard buttons/roles, result codes and replaceable header/footer/content exist; the full button-box Container API does not. |
| ToolTip | `tool_tip`, `item::attached<tool_tip_attached>()` | **ready** for text, delay, timeout, visible and show/hide, backed by a shared per-scene popup. |
| ProgressBar | `progress_bar` | **partial**: determinate and animated indeterminate modes plus read-only logical/visual positions work; inherited RTL mirroring is missing. |
| ScrollIndicator | `scroll_indicator`, `item::attached<scroll_indicator_attached>()` | **ready** for the standalone control and attached horizontal/vertical Flickable bindings with movement activity. |
| SpinBox | `spin_box` | **ready** for the implemented integer subset; `double_spin_box` separately covers Qt 6 DoubleSpinBox. |
| Overlay | `window::overlay` | **ready** as the native per-window overlay target; no attached singleton wrapper. |
| TabBar | `tab_bar` | **partial** pending the common container model and QML position/attached metadata. |
| StackView | `stack_view` | **partial**: native owned push/pop/replace/clear/get, current item, depth, empty state and focus transfer exist; targeted navigation, attached metadata and transitions are missing. |

### QtQuick.Layouts

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Layout | `item::layout()` / `layout_attached` | **ready** for minimum/preferred/maximum/fill/alignment/margin/stretch hints and grid placement/span metadata consumed by the corresponding layouts. |
| RowLayout, ColumnLayout | `row_layout`, `column_layout` | **ready** for linear size negotiation, margins, alignment, stretch factors, RTL and uniform cells. |
| GridLayout | `grid_layout` | **ready** for automatic/explicit placement, spans, size negotiation, spacing, alignment, RTL and uniform cell widths/heights. |

### QtQuick.Window

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Window | `window` | **partial**: rendering, dimensions, focus, DPR, themes and native system-move requests exist. Borderless creation/change and SDL draggable-region hit-tests are native extensions; Wayland uses the latter, not direct `start_system_move`. Visibility/state/screen selection and Qt's full flags API remain smaller. |
| Screen | `window::screen` / `screen` | **partial**: observable per-window geometry, usable/virtual desktop, name, orientation and scale exist; hardware identity and physical DPI are unavailable from portable SDL3. |

### Effects and shapes

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Glow | `glow` | **ready** for the supported Qt 5 compatibility semantics. |
| InnerShadow | `inner_shadow` | **ready**. |
| RectangularGlow | `rectangular_glow` | **ready**. |
| DropShadow | `drop_shadow` | **ready** for the implemented Qt5Compat source/radius/color/spread/offset/sample/cache subset. |
| OpacityMask | `opacity_mask` | **ready** for source, mask_source, invert and cached. |
| RadialGradient | `radial_gradient` | **ready** for the Qt 5 GraphicalEffects item, including the `source` alpha mask. |
| ConicalGradient | `conical_gradient` | **ready** for the Qt5Compat gradient item with angle, offsets and optional source-alpha mask; not a ShapePath conical fill. |
| Shape, ShapePath | `shape`, `shape_path` | **ready**. |
| PathAngleArc, PathLine | `path_angle_arc`, `path_line` | **ready**. |

### Virtual keyboard

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| InputContext | scene text-input hooks + neutral composition events | **partial**: committed text, preedit text/range and the candidate-area rectangle cross the host boundary. Surrounding-text queries, selection updates and keyboard visibility remain missing. |

## Delivery plan

Each numbered item is intended to be its own commit unless tests expose a reason
to split it further.

1. **Finish positioners (complete):** `grid` and `flow` now build on
   `positioner` and deferred polish with their stable Qt 6 geometry behavior.
   Transition, RTL, and alignment gaps remain documented.
2. **Dynamic navigation (core complete):** native construction and ownership
   remain the baseline. Optional `component`/`loader` factory adapters now exist,
   with deferred-polish rather than background incubation. `stack_view` implements the
   owned page lifecycle, push/pop/replace/clear/get, current item, depth, and
   focus transfer without depending on a generic container. Targeted navigation,
   attached page metadata, and transitions remain follow-up work.
3. **Size-negotiating layouts (linear and grid complete):** attached
   `item::layout()` metadata is consumed by `row_layout`, `column_layout` and
   `grid_layout`, including grid placement and spans.
4. **Input routing (shortcut and pointer core complete):** application/window
   `shortcut` dispatch and independent pointer-handler routing with explicit
   grab arbitration are implemented. `tap_handler` provides the ordinary
   mouse gesture policies and signals; `drag_handler` adds threshold-based
   translation, target/null operation, axis constraints and snap modes. Extend
   key routing only after priority and forwarding semantics are defined.
5. **Missing platform/control surface:** the standalone non-interactive
   `scroll_indicator` and observable per-window `screen` information are
   complete, including attached Flickable indicators. Popup close/dim/transitions,
   Dialog standard buttons and Text alignment/fitting/style/naming are implemented;
   finish the remaining ordinary gaps described in the inventory, not these
   already-completed members;
   `progress_bar` now has read-only positions and animated indeterminate mode.
6. **Animation foundation (native group subset complete):** common `animation`,
   sequential/parallel ownership/scheduling and typed `property_action<T>` are
   implemented. Scale/opacity use numeric animations by choice; pause/direction,
   additional value interpolators and anchor animation remain broader coverage
   gaps, not implemented by the current subset.
7. **States and transitions (native policy):** use explicit reactive bindings
   for current state-dependent values, optionally with Behavior. A QML state
   interpreter/change rollback/transition matcher is intentionally not part of
   this delivery; see [native patterns](qml-native-patterns.md).
8. **Effects migration (port subset complete):** native `shader_effect` has a
   local SkSL fragment-file contract. `conical_gradient`, `drop_shadow` and
   `opacity_mask` adapters are implemented. Qt shader-package/vertex-shader
   compatibility is not supplied by this native contract.
9. **Virtual keyboard:** introduce an input-method abstraction first, then an
   `input_context` implementation so platform and third-party virtual keyboards do
   not couple directly to `text_input`.

## First implementation tranche

The first tranche now includes `grid`, `flow`, and the core `stack_view`.
These are bounded additions that reuse the existing item tree and
`positioner::polish()`
contract, unblock common QtQuick screens, and do not depend on unresolved
ownership, attached-property, or animation architecture. Tests cover invisible
and zero-sized children, wrapping and order, spacing and padding, geometry
changes, and forced polishing.

## Qt 6 reference baseline

- [Grid](https://doc.qt.io/qt-6/qml-qtquick-grid.html) and
  [Flow](https://doc.qt.io/qt-6/qml-qtquick-flow.html)
- [ScrollIndicator](https://doc.qt.io/qt-6/qml-qtquick-controls-scrollindicator.html)
  and [StackView](https://doc.qt.io/qt-6/qml-qtquick-controls-stackview.html)
- [Layout](https://doc.qt.io/qt-6/qml-qtquick-layouts-layout.html),
  [RowLayout](https://doc.qt.io/qt-6/qml-qtquick-layouts-rowlayout.html), and
  [ColumnLayout](https://doc.qt.io/qt-6/qml-qtquick-layouts-columnlayout.html)
- [Shortcut](https://doc.qt.io/qt-6/qml-qtquick-shortcut.html),
  [PointerHandler](https://doc.qt.io/qt-6/qml-qtquick-pointerhandler.html),
  [TapHandler](https://doc.qt.io/qt-6/qml-qtquick-taphandler.html),
  [DragHandler](https://doc.qt.io/qt-6/qml-qtquick-draghandler.html), and
  [Screen](https://doc.qt.io/qt-6/qml-qtquick-window-screen.html)
- [Qt Quick Effects](https://doc.qt.io/qt-6/qtquick-effects-qmlmodule.html) and
  [Qt 5 Compatibility Graphical Effects](https://doc.qt.io/qt-6/qt5compat-graphicaleffects.html)
