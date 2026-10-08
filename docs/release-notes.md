# Release notes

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
