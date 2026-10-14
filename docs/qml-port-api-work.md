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
