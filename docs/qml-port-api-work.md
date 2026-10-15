# Qt Quick API compatibility updates

Scope: public API compatibility with Qt 6 and native C++ equivalents.

This log describes implemented API updates, not complete Qt/QML compatibility.
See [current coverage](qml-usage-coverage-plan.md) and
[remaining compatibility gaps](qml-port-remaining-gaps.md). Loader is an optional
native factory adapter; ordinary C++ ownership also supports dynamic construction.
The MouseArea payload additions are a subset: Qt 6 MouseEvent.flags is
still absent; MouseEvent compatibility remains incomplete.

- [x] Text.text (text_item implementation with public text alias)
- [x] Text alignment, fitted font sizes and text styles
- [x] Font capitalization
- [x] AbstractButton release/cancel/hold signals and focus reason
- [x] MouseArea event payloads, release/hold/double-click and drag
- [x] Image fill modes
- [x] Popup close policy, dim and enter/exit transitions
- [x] Dialog standard buttons and button box
- [x] ListView add/displaced animations
- [x] Window.startSystemMove (X11, Win32 and Cocoa; unsupported hosts return false)
- [x] Attached ToolTip
- [x] Attached ScrollIndicator
- [x] ConicalGradient
- [x] ShaderEffect (native SkSL fragment shaders)
- [x] GridLayout
- [x] Loader (C++ source_component factories; asynchronous creation is deferred polish)
- [x] DropShadow
- [x] OpacityMask

Label is provided by the existing controls module.
Material is a style/attached API rather than a missing component; the global
styling mechanism is outside these component-level API updates.

Qt 6 retains ConicalGradient, DropShadow and OpacityMask through
Qt5Compat.GraphicalEffects, so they remain in scope. ShaderEffect in Qt 6 uses
precompiled QShader (.qsb) packages, not inline Qt 5 GLSL.

Native adapters preserve Circle's architecture: Loader uses C++ factories,
transitions target typed numeric properties, and ShaderEffect uses native SkSL.
There is no QML interpreter, state machine or translation
system added by this work. Direct Window.start_system_move returns false on
Wayland, Emscripten and dummy hosts; X11, Win32 and Cocoa use native move requests.
Wayland custom title bars instead use Window.set_system_move_hit_test, which
lets SDL supply the compositor's input serial. Borderless windows are available
through the constructor's third argument and set_borderless; see architecture.md.

API migrations: popup dismissal booleans become close_policy flags. Dialog
accept/reject text/visibility properties and finished/no_result are replaced by
standard_buttons, standard_button() and integer result codes. Custom dialog
header/footer/content references require an external owning ptr; default parts
remain owned by Dialog. Button constants open_button, close_button and
reset_button avoid native C++ collisions with the corresponding methods/signals.

Validation: all native targets and examples compile in build/api-gaps;
358 headless CTest cases pass. ShaderEffect, ConicalGradient, DropShadow and
OpacityMask also pass Ganesh/OpenGL tests on an NVIDIA GPU (26 assertions).
Native system-move implementations for Win32 and Cocoa were not run on this
Linux host; the dummy-host unsupported result is covered by CTest.

Follow-up window validation: 361 headless CTest cases pass. Borderless creation
and decoration changes also pass on X11 with both raster and OpenGL; native
move hit-test installation/replacement/removal passes on X11. SDL's Wayland
implementation was checked for both xdg-toplevel and libdecor move paths, but
a live Wayland drag was not tested (this host only has an X11 session).

## Native composition and DSL follow-up — 2026-10-15

- Added the common animation lifecycle and owned sequential/parallel groups,
  nested playback, loops, cancellation and sequential tick-time propagation.
- Added `property_action<T>` for immediate assignments, including nonnumeric
  values. Duration-zero NumberAnimation is not used as a substitute.
- Kept scale/opacity on ordinary number_animation by design; documented the
  difference from Qt's scene-graph/render-thread Animators.
- Fixed COMPONENT/BODY/DECLARE inheritance with free template child lookup and
  explicit BODY types, including inherited declarations and non-item handlers.
- Documented state bindings as the selected native pattern. Translation bindings
  are a temporary workaround; library localization is planned, not implemented.
- Linked and clarified the already-existing Behavior documentation. Behavior
  remains specific to an owned number_animation, not arbitrary animation groups.
- Fixed explicit numeric from=0 and resetting an unset start through NaN.

Verification: all native targets/examples compile; 382 headless CTest cases
pass. A focused ASan/UBSan executable passes 112 assertions in 21 animation,
PropertyAction and DSL test cases. It instruments the new animation sources and
test code against the prebuilt Circle library; leak detection is disabled, so
this is not a full-library sanitizer or leak audit. Native binding examples and
the DSL inheritance reproducer pass syntax-only compilation.

The skill validator still cannot run because PyYAML is unavailable; changed
skill frontmatter/links were reviewed directly. Current compatibility gaps
are documented in
[the API inventory](qml-port-remaining-gaps.md).
