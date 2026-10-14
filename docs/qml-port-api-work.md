# Qt Quick API compatibility updates

Scope: public API compatibility with Qt 6 and native C++ equivalents.

- [x] Text.text (text_item implementation with public text alias)
- [x] Text alignment, fitted font sizes and text styles
- [x] Font capitalization
- [x] AbstractButton release/cancel/hold signals and focus reason
- [x] MouseArea event payloads, release/hold/double-click and drag
- [x] Image fill modes
- [ ] Popup close policy, dim and enter/exit transitions
- [ ] Dialog standard buttons and button box
- [ ] ListView add/displaced animations
- [ ] Window.startSystemMove
- [x] Attached ToolTip
- [ ] Attached ScrollIndicator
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
