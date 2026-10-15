# Release notes

## Unreleased — native animation composition and inherited DSL

- Added common `animation`, owned/nested `sequential_animation` and
  `parallel_animation` groups, finite/infinite loops and shared-clock playback.
  Sequential steps preserve unused tick time; stop/destruction cancels children.
- Added immediate typed `property_action<T>` for arbitrary property assignments.
- Fixed explicit numeric `from = 0`; NaN now represents an unset/reset start.
- Fixed multi-level COMPONENT/BODY/DECLARE inheritance through free template
  child lookup and explicit BODY types, without virtual inheritance.
- Documented state-dependent bindings as the chosen native idiom. Translation
  bindings are temporary; library localization is planned. Added direct links
  to existing Behavior documentation and clarified that Behavior still owns a
  numeric animator, not an arbitrary group.

Scale/opacity use `number_animation`, by design. This publishes intermediate
reactive values on the owner thread; it is not Qt's render-thread Animator
semantics. See [animations](user-guide.md#timing-and-animation) and
[native patterns](qml-guide.md#native-substitutes-for-qml-mechanisms).

## Unreleased — QML port API additions

- Added Text's `text` property through the `text_item` implementation/public
  `text` alias, alignment, fitting/minimum sizes, styles and font capitalization.
  `value` remains a reference to the same property.
- Added Image fill modes/alignment, button release/cancel/hold and focus reasons,
  MouseArea gesture payloads and drag, and native ListView add/displaced
  transitions. MouseEvent still lacks Qt's `flags` property.
- Added Popup close-policy flags, dim and numeric enter/exit transitions, Dialog
  standard buttons/results/replacement parts, and `dialog_button_box`.
- Added attached ToolTip/ScrollIndicator, GridLayout, ConicalGradient,
  DropShadow and OpacityMask adapters, native SkSL ShaderEffect, and optional
  native component/Loader factories. Loader asynchronous creation is deferred
  owner-thread polish, not background incubation or QML loading.
- Added borderless window creation/decoration changes, native system-move
  requests and SDL draggable-region hit-tests. Wayland uses the hit-test path;
  direct `start_system_move()` remains unsupported there.

Migration: replace Popup dismissal booleans with `close_policy`. Replace
Dialog accept/reject text/visibility and `finished`/`no_result` with standard
buttons and result codes; retain external owners for custom Dialog parts.
Shaders use local SkSL, not Qt `.qsb`. Keep transition owners alive while
assigned to Popup/ListView tracking references.

Full state/change interpretation, state-selected transitions, dedicated
render-thread animators, localization and Material styling remain outside this
delivery. Groups and typed actions are included by the follow-up above. See
[remaining work](roadmap.md) and
[current coverage](qml-guide.md#coverage-inventory) for limitations.
Historical verification is recorded in the
[implementation journal](history/qml-port-api-work.md).

## Unreleased — embedded rendering facade

- Added `circle::embedded_view`, the recommended single-object integration for
  frame-driven native OpenGL/OpenGL ES hosts.
- Added per-view runtime, timer, animation, mutable-font and posted-event
  isolation. Multiple SO/DLL plugins may share one `circle-core` image and one
  native GL context without coordinating Circle objects.
- Added automatic GLX/EGL/Win/macOS current-context discovery, current-FBO
  refresh, context replacement/abandonment and a per-context Ganesh device
  registry.
- Added the default `preserve` GL-state policy and the opt-in `host_resets`
  policy. Circle submits but never presents a host framebuffer.
- Added neutral synchronous input, a bounded asynchronous event queue and
  optional cursor, clipboard and IME services.
- Kept the explicit `runtime`/`scene`/`raster_target`/
  `external_opengl_device` API as the advanced CPU, offscreen, reactive and
  custom-loader integration path.

Limitations: the facade requires a current native desktop GL/GLES context;
borrowed WebGL, Vulkan, Metal and Direct3D are not supported. The initial
backend accepts only a zero-origin viewport whose physical dimensions match
logical size × DPR. View lifecycle, mutation and rendering are owner-thread
operations. Plugins must destroy their view before unload and resolve the same
shared `circle-core` library image.
