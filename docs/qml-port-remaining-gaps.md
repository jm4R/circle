# QML compatibility gaps

Compatibility notes for Circle's native C++ API and Qt Quick.
This document describes public capabilities, native alternatives and limitations.

For broader Qt coverage across supported subsystems, see
[the coverage inventory](qml-usage-coverage-plan.md). For implementation and
platform-test history, see [the work log](qml-port-api-work.md).

## Missing API in existing components

Button release/cancel/hold/focus members, MouseArea
release/hold/double-click/drag, Text naming/alignment/fitting/styles/font
capitalization, Image aspect-fit, Popup close/dim/enter/exit, Dialog Yes/No,
ListView add/displaced and attached ToolTip/ScrollIndicator APIs are present.

**MouseEvent payload compatibility** remains partial:
`mouse_event` has coordinates, button/buttons, modifiers, was_held, accepted and
native `is_click`, but no Qt 6 `flags` property (including the double-click-created
event flag). These signal/drag capabilities do not establish full MouseArea
compatibility; accepted-button filters and general propagation are also outside
the current subset.

## Missing components

Native animation composition is available through:
`sequential_animation`, `parallel_animation` and `property_action<T>`. Groups own
their children, support nesting/loops and carry elapsed time through their steps;
typed actions assign immediately. See [animation composition](animations.md).

Separate `ScaleAnimator`/`OpacityAnimator` types are deliberately not added:
`number_animation` supplies the visual effect on scale/opacity. It publishes
intermediate properties on the owner thread, not Qt's scene-graph/render-thread
Animator semantics. That difference is documented, not silently equated.

Standalone `State`, `PropertyChanges` and `AnchorChanges` types also remain
absent as standalone objects. State-dependent values use native bindings;
automatic state restoration is not implemented.

## Missing mechanisms

- **States and state-selected transitions:** no declarative state selection,
  reversible PropertyChanges/AnchorChanges or QML Transition matching. Numeric
  Popup/ListView transitions do not supply this system. Explicit bindings,
  optionally with Behavior, are the chosen current substitute; see
  [native patterns](qml-native-patterns.md#states-explicit-bindings).
- **Localization (planned):** no library `qsTr`/`tr`, translation catalogs or
  language-selection service. Application-owned language/dictionary bindings
  are the temporary substitute. Built-in labels remain English; a library
  mechanism is planned for future work.
- **Material styling:** no Qt Quick Controls Material style or attached
  `Material.*` API. Per-scene light/dark/custom themes exist, but do not implement
  a global Material styling mechanism.

`Behavior on X` is not a remaining absence: `object::behavior_on()` already
supports changes/bindings of `property<unit>` through an owned number_animation.
Its restriction to numeric properties is documented in [Behavior](behavior.md).

## Architectural differences and limitations

- **DSL inheritance (resolved):** COMPONENT/DECLARE/BODY now support inherited
  components. Free template child lookup and explicit BODY types remove the
  duplicate CRTP aliases. Three-level inheritance, inherited declared children
  and non-item handlers are covered by tests; the inheritance reproducer compiles.
- **Shader assets:** native ShaderEffect uses SkSL.
  QML shaders need adaptation; Qt `.qsb` packages and custom vertex shaders are
  not read directly. This is an accepted native contract, not a still-missing
  ShaderEffect component.
- **Dynamic construction:** native C++ ownership and factories support
  dynamic item construction. The optional `loader` provides a factory facade;
  its asynchronous mode defers creation to owner-thread polish, without QML
  URL loading or background incubation.

- **Native move:** direct `start_system_move()` is supported on X11, Win32 and
  Cocoa, but not Wayland. Wayland uses an SDL draggable-region predicate
  installed before the press (`set_system_move_hit_test`). Borderless creation
  and decoration changes exist. Wayland dragging has not been tested live on
  this X11 host; Win32/Cocoa move implementations also lack a local live test.
- **Native language equivalents:** Connections uses signals/connect and
  Layout uses `item::layout()`. Qt.rgba has no normalized-float helper:
  channels require explicit conversion to the 8-bit color constructor or argb.

## API coverage summary

"Present" below identifies an implemented capability, not that every
member/semantic of the corresponding Qt type is implemented.

| Qt API or capability | Current status / evidence |
|---|---|
| Text alignment, Fit/minimum sizes, Raised/styleColor, text instead of value | Present: `text_item`/`text` in `include/circle/text.hpp`; value remains an alias |
| Font.AllUppercase | Present: `font::capitalization` and Unicode display conversion |
| Button released/canceled/press_and_hold/focus_reason | Present: `controls/abstract_button.hpp` and inherited `controls/control.hpp` |
| MouseArea gesture signals, drag, full event payload | Signals/drag present in `mouse_area.hpp`; payload still lacks Qt 6 flags |
| Image.PreserveAspectFit | Present: `image::fill_mode`, including all seven modes |
| ListView add/displaced | Present: `list_view_base::add_transition`/`displaced` with native transition references; `add_transition` avoids hiding `item::add()` |
| Popup closePolicy/dim/transitions | Present: `controls/popup.hpp`; typed numeric transitions, not state matching |
| Label and Dialog.Yes/No | Label already existed; Dialog standard buttons and button box now exist |
| Attached ToolTip | Present: `item::attached<tool_tip_attached>()` |
| Attached ScrollIndicator.horizontal/vertical | Present: `flickable.attached<scroll_indicator_attached>()` |
| GridLayout and Layout hints | Present: grid and linear layouts consume `item::layout()` metadata |
| ConicalGradient | Present: Qt5Compat-shaped gradient item, not a ShapePath fill type |
| ShaderEffect | Present under the selected native SkSL contract; no .qsb/vertex pipeline |
| DropShadow and OpacityMask adapters | Present: `drop_shadow.hpp` and `opacity_mask.hpp` |
| Loader | Optional native adapter now present; native factories/ownership also support dynamic construction |
| Behavior on X | Already present for numeric properties via `behavior_on()` |
| State/PropertyChanges/AnchorChanges/Transition | Explicit bindings are the chosen native substitute; no interpreter/restoration/matcher implemented |
| SequentialAnimation/ParallelAnimation/PropertyAction | Present: owned groups and typed immediate property_action<T> |
| ScaleAnimator/OpacityAnimator | NumberAnimation chosen instead; Qt render-thread semantics intentionally not implemented |
| qsTr/tr, catalogs and dynamic translation selection | Library mechanism planned; application bindings are the temporary substitute |
| Material.* | Material styling/attached API missing; ordinary themes are available |
| Window.startSystemMove / title-bar dragging | Native request on X11/Win32/Cocoa; proactive SDL hit-test on Wayland |
| Connections, gradient orientation, containsMouse bindings | Existing native equivalents |
| Qt.rgba | No normalized-float helper; explicit channel conversion is required |
| RadialGradient, Shape/PathAngleArc/PathLine, Glow/InnerShadow/RectangularGlow, Flickable, Shortcut | Available native primitives and effects |
| Derived COMPONENT with DECLARE | Fixed: free template helper and explicit BODY type; inheritance tests pass |

## Compatibility notes

Image may paint outside its bounds with `clip=false`,
including in preserve-aspect-crop mode. Direct Image texture sampling excludes
fill-mode presentation; use a layer or ShaderEffectSource to capture it. Layout
children with `fill_width`/`fill_height=false` keep their preferred size. As in
Qt Quick Controls, Popup release-outside policies currently require `modal=true`.
These are not missing compatibility fixes.

Inside a component derived from `circle::text`, use a qualified child type such
as `CHILD(circle::text, caption)`: the inherited `text` property hides the bare
type name according to normal C++ lookup rules.

## Verification

Public headers and implementations were checked for compatibility. Syntax-only
checks passed for native Loader, attached ToolTip/ScrollIndicator, ListView
transition and borderless/move-hit-test usage. The initially failing DSL
inheritance reproducer now compiles. New group/action/DSL regression tests cover
time propagation, nested groups, immediate assignments, stop/restart callbacks,
target moves/destruction and owner destruction. See the current test totals in
[the work log](qml-port-api-work.md).
Skill-reference updates were checked against the same API inventory. The
bundled skill validator could not run because the installed Python environments
lack PyYAML; their frontmatter and relative links were reviewed directly.
