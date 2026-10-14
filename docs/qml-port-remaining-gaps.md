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

These animation types have no public counterpart:

- `SequentialAnimation` and `ParallelAnimation`;
- `PropertyAction`;
- `ScaleAnimator` and `OpacityAnimator` with Qt animator semantics.

`number_animation` can animate scale and opacity, but is not a render-thread
Animator implementation. Native `transition` can play its numeric specifications
in parallel, but is not a general ParallelAnimation/SequentialAnimation group.

`State`, `PropertyChanges` and `AnchorChanges` are absent as types as well; their
missing shared mechanism is described below to avoid counting them twice.

## Missing mechanisms

- **States and state-selected transitions:** no declarative state selection,
  reversible PropertyChanges/AnchorChanges or QML Transition matching. Numeric
  Popup/ListView transitions do not supply this system.
- **Localization:** no `qsTr`/`tr`, translation catalogs or reactive language
  switching. Built-in labels remain English.
- **Material styling:** no Qt Quick Controls Material style or attached
  `Material.*` API. Per-scene light/dark/custom themes exist, but do not implement
  a global Material styling mechanism.

`Behavior on X` is not a remaining absence: `object::behavior_on()` already
supports changes/bindings of `property<unit>` through an owned number_animation.
Its restriction to numeric properties is documented in [Behavior](behavior.md).

## Architectural differences and limitations

- **DSL inheritance:** `COMPONENT(other_component, Derived)` with `DECLARE`
  still fails with ambiguous `component_t`. This was reproduced against the
  current headers with a syntax-only compiler check. Composition or a native
  Circle base is the documented workaround; this API version does not support that inheritance pattern.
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
| ListView add/displaced | Present: `list_view_base::add`/`displaced` with native transition references |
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
| State/PropertyChanges/AnchorChanges/Transition | State/change system missing; native numeric transition exists but does not replace it |
| SequentialAnimation/ParallelAnimation/PropertyAction | Missing |
| ScaleAnimator/OpacityAnimator | Numeric animation available; dedicated Animator semantics missing |
| qsTr/tr, catalogs and dynamic translation selection | Missing |
| Material.* | Material styling/attached API missing; ordinary themes are available |
| Window.startSystemMove / title-bar dragging | Native request on X11/Win32/Cocoa; proactive SDL hit-test on Wayland |
| Connections, gradient orientation, containsMouse bindings | Existing native equivalents |
| Qt.rgba | No normalized-float helper; explicit channel conversion is required |
| RadialGradient, Shape/PathAngleArc/PathLine, Glow/InnerShadow/RectangularGlow, Flickable, Shortcut | Available native primitives and effects |
| Derived COMPONENT with DECLARE | Still fails with ambiguous component_t; composition/native-base workaround |

## Verification

Public headers and implementations were checked for compatibility. Syntax-only
checks passed for native Loader, attached ToolTip/ScrollIndicator, ListView
transition and borderless/move-hit-test usage. A negative DSL inheritance check
reproduced the documented ambiguity. Documentation-only changes do not alter runtime behavior. The implementation baseline's latest
verification remains 361 passing headless CTest cases plus the documented X11
and GPU checks; the tests were not rerun for documentation-only edits.
Skill-reference updates were checked against the same API inventory. The
bundled skill validator could not run because the installed Python environments
lack PyYAML; their frontmatter and relative links were reviewed directly.
