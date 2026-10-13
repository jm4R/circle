# QML usage coverage and implementation plan

Cross-subsystem priorities and delivery gates are defined in
[engine-roadmap.md](engine-roadmap.md). This document remains the detailed API
coverage inventory; it does not override the roadmap's dependency order.

## Scope and compatibility rule

This inventory is deduplicated from the application QML type list. The source
application used Qt 5, while Circle targets the Qt 6 API shape translated to
lowercase C++ type names and `snake_case` members. A native C++ mechanism counts
as functional coverage when a standalone QML object would only wrap language
features, but it is marked partial when source-level QML compatibility is not
available.

Qt 5 `QtGraphicalEffects` is not a first-class Qt 6 module. Qt 6 applications
normally use `QtQuick.Effects.MultiEffect`; compatibility types live in
`Qt5Compat.GraphicalEffects`. Circle should therefore extend `multi_effect`
first and add legacy-shaped adapters only where the migrated application needs
the old object API.

Legend: **ready** means a usable direct or deliberately native equivalent;
**partial** means the main capability exists but the QML contract is incomplete;
**missing** means no suitable public equivalent exists.

## Coverage inventory

### QtQuick and QtQml

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Item | `item` | **partial**: core tree, geometry, anchors, focus, transforms and layer exist; many attached and read-only Qt properties do not. |
| Rectangle | `rectangle` | **ready** for the used visual primitive subset. |
| Image | `image` | **partial**: synchronous loading and a smaller fill/cache/status API. |
| BorderImage | `border_image` | **partial**: nine-slice source, per-axis `stretch`/`repeat`/`round` tiling and synchronous loading exist; async/cache/mirror/status/progress do not, matching `image`'s gaps. |
| Text | `text` | **partial**: rendering and the four wrap modes exist, but the public property is still `value`, not QML `text`. |
| TextInput | `text_input` | **partial**: QML member names and UTF-16 positions, selection, mouse/word selection, clipboard, undo, all echo modes, maximum length, alignment, padding, auto-scroll and the `accepted`/`editing_finished`/`text_edited` signals exist; validators, input masks, `wrap_mode`, overwrite mode and cursor delegates do not. |
| TextEdit | `text_edit` | **partial**: plain-text multi-line editing shares the TextInput editing model and adds the four wrap modes, tab stops, line navigation, `line_count`, `select_by_keyboard` and `append()`; rich text, `text_margin`, overwrite mode, cursor delegates and `TextEdit.flickable` do not exist. |
| MouseArea | `mouse_area` | **partial**: click/hover/press basics and `pressed_changed(mouse_event&)` (QML `pressed(mouse)`) exist; button masks, drag and the other mouse-event signals do not. |
| Flickable | `flickable` | **partial**: scrolling and clipping exist; bounds behavior, velocity/flick physics and transform-correct deltas remain gaps. |
| Row, Column | `row`, `column` | **ready** for basic positioner behavior; transition and RTL APIs are missing. |
| Grid | `grid` | **partial**: Qt 6 row/column flow, spacing and geometry behavior exist; alignment, RTL and positioner transitions remain. |
| Flow | `flow` | **partial**: Qt 6 flow direction, wrapping, spacing and padding exist; RTL and positioner transitions remain. |
| Repeater | `repeater<T>` / `CHILDREN` | **ready** as a typed native equivalent. |
| Loader | `ptr<item>`, `make_ptr<T>()`, C++ control flow | **ready** as a deliberate native equivalent; no dedicated wrapper is planned unless real asynchronous incubation appears. |
| Timer | `timer` | **ready** for the ordinary timer subset. |
| ListView | `list_view<T>` | **partial**: typed model, delegate recycling and two orientations exist; highlight, sections, current item and broader view API do not. |
| ListModel, ListElement | `list_model<T>`, `vector_model<T>` | **ready** as typed native model/row values; no runtime declarative `ListElement` object. |
| Gradient, GradientStop | `gradient`, `gradient_stop` | **ready** as value types for linear rectangle gradients; object-list mutation API is not QML-shaped. |
| Component | `COMPONENT` macros, C++ types and lambdas | **ready** as compile-time component construction and a native runtime factory idiom; no standalone object is needed. |
| Connections | `signal::connect` | **ready** as the native C++ mechanism; no standalone compatibility type. |
| QtObject | `object` | **ready** as the non-visual base object. |
| Keys | `item::key_pressed`, `key_released` | **partial**: basic focused-key routing exists; attached priority/forwarding API does not. |
| Font | `font` | **ready** as a value object for the supported text stack. |
| Easing | `easing_curve`, `easing` | **ready** for current number animation curves. |
| Animation, NumberAnimation | `number_animation` | **partial**: numeric animation exists, but there is no common public animation group interface. |
| SequentialAnimation, ParallelAnimation | none | **missing**. |
| PropertyAction, AnchorAnimation | none | **missing**. |
| OpacityAnimator, ScaleAnimator | none | **missing**; current numeric animation can target the properties but does not implement animator semantics. |
| State, PropertyChanges, AnchorChanges, Transition | none | **missing**: requires a state/change/action model and transition selection engine. |
| ShaderEffect | none | **missing**; `shader_effect_source` only captures input and is not a programmable effect. |
| Shortcut | `shortcut` | **partial**: window/application contexts, text chords, alternatives, auto-repeat and ambiguity work; StandardKey, multi-stroke sequences and native text translation are missing. |
| TapHandler | `tap_handler` | **partial**: passive/exclusive gesture policies, mouse button and modifier filters, point/press/tap state, multi-tap and long press work; device filters, per-frame `time_held` and `exclusive_signals` are missing. |
| DragHandler | `drag_handler` | **partial**: mouse threshold recognition, exclusive grabbing, target/null translations, axis constraints and snap modes work; multi-point/device filters, velocity and attached drag-and-drop remain missing. |

### QtQuick.Controls

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Label | `label` | **partial** because the underlying text naming and metrics API are incomplete. |
| Popup | `popup` | **partial**: overlay, modality and focus restoration exist; close policy and QML signal/property collisions remain unresolved. |
| Dialog | `dialog` | **partial**: modal content and accept/reject work; standard buttons, header/footer and final result contract remain planned. |
| ProgressBar | `progress_bar` | **partial**: determinate and animated indeterminate modes plus read-only logical/visual positions work; inherited RTL mirroring is missing. |
| ScrollIndicator | `scroll_indicator` | **partial**: the standalone non-interactive control, QML properties, visual metrics and theming exist; attached Flickable properties and movement integration are missing. |
| SpinBox | `spin_box` | **ready** for the implemented integer subset; `double_spin_box` separately covers Qt 6 DoubleSpinBox. |
| Overlay | `window::overlay` | **ready** as the native per-window overlay target; no attached singleton wrapper. |
| TabBar | `tab_bar` | **partial** pending the common container model and QML position/attached metadata. |
| StackView | `stack_view` | **partial**: native owned push/pop/replace/clear/get, current item, depth, empty state and focus transfer exist; targeted navigation, attached metadata and transitions are missing. |

### QtQuick.Layouts

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Layout | `item::layout()` / `layout_attached` | **partial**: minimum/preferred/maximum/fill/alignment/margin/stretch metadata is consumed by linear layouts; GridLayout fields are stored for later. |
| RowLayout, ColumnLayout | `row_layout`, `column_layout` | **ready** for linear size negotiation, margins, alignment, stretch factors, RTL and uniform cells. |

### QtQuick.Window

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Window | `window` | **partial**: rendering, dimensions, focus, DPR and themes exist; visibility/state/screen selection API is smaller. |
| Screen | `window::screen` / `screen` | **partial**: observable per-window geometry, usable/virtual desktop, name, orientation and scale exist; hardware identity and physical DPI are unavailable from portable SDL3. |

### Effects and shapes

| QML type | Circle equivalent | Status and important gap |
|---|---|---|
| Glow | `glow` | **ready** for the supported Qt 5 compatibility semantics. |
| InnerShadow | `inner_shadow` | **ready**. |
| RectangularGlow | `rectangular_glow` | **ready**. |
| DropShadow | `multi_effect` shadow or `rectangular_shadow` | **partial**: capability exists, but there is no legacy-shaped `drop_shadow` adapter. |
| OpacityMask | `multi_effect` mask | **partial**: capability exists, but there is no legacy-shaped `opacity_mask` adapter. |
| RadialGradient | `radial_gradient` | **ready** for the Qt 5 GraphicalEffects item, including the `source` alpha mask. |
| ConicalGradient | none | **missing**. |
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
2. **Dynamic navigation (core complete):** `Component` and `Loader` deliberately
   map to native C++ construction and ownership. `stack_view` now implements the
   owned page lifecycle, push/pop/replace/clear/get, current item, depth, and
   focus transfer without depending on a generic container. Targeted navigation,
   attached page metadata, and transitions remain follow-up work.
3. **Size-negotiating layouts (linear complete):** attached `item::layout()`
   metadata and the separate `row_layout` / `column_layout` engines are
   complete. A future `grid_layout` can consume the already-present grid fields.
4. **Input routing (shortcut and pointer core complete):** application/window
   `shortcut` dispatch and independent pointer-handler routing with explicit
   grab arbitration are implemented. `tap_handler` provides the ordinary
   mouse gesture policies and signals; `drag_handler` adds threshold-based
   translation, target/null operation, axis constraints and snap modes. Extend
   key routing only after priority and forwarding semantics are defined.
5. **Missing platform/control surface:** the standalone non-interactive
   `scroll_indicator` and observable per-window `screen` information are
   complete; add attached Flickable integration and the remaining
   ordinary gaps in `tab_bar`, `dialog`, `popup`, `text`, and `text_input`;
   `progress_bar` now has read-only positions and animated indeterminate mode.
6. **Animation foundation:** introduce a common animation/action interface and
   group scheduling, then `sequential_animation`, `parallel_animation`,
   `property_action`, animator variants and anchor animation.
7. **States and transitions:** add state activation and reversible
   `property_changes`/`anchor_changes`, followed by transition matching and
   animation ownership. Do not encode state changes as ad-hoc callbacks.
8. **Effects migration:** add general `shader_effect` only with a defined shader
   asset/compilation contract. Prefer extending `multi_effect`; add
   conical gradients and legacy drop-shadow/mask adapters only where source
   migration requires their exact API.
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
