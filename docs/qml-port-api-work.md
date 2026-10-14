# Qt Quick API compatibility updates

Scope: public API compatibility with Qt 6 and native C++ equivalents.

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
- [ ] ShaderEffect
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

Local verification build: build/api-gaps. The existing build/debug cache refers
to gcc-13, which is unavailable in the current environment.
