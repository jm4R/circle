# External SDL/OpenGL host

This is the recommended frame-driven integration. SDL is only the sample host:
it owns the window, current OpenGL context, event loop and swap operation.
The plugin-side `circle_plugin_view` owns exactly one `circle::embedded_view` and
forwards the host lifecycle:

```text
init(context) -> set_size(logical size, DPR) -> on_update(dt)
              -> on_event(native event) -> on_render() -> host presents
```

The example intentionally contains no explicit Circle `runtime`, `scene`,
`render_target`, `external_opengl_device` or scheduling callbacks. It also shows
optional cursor, clipboard and IME services. `embedded_view` discovers the bound
framebuffer and viewport on every render, preserves documented GL state by
default, submits Circle work, and never swaps buffers.

Build and run:

```sh
cmake --preset debug
cmake --build build/debug --target circle-external-sdl-host
./build/debug/examples/external-sdl-host/circle-external-sdl-host
```

Pass `--smoke-test` to render and present one frame. The source uses installed
Circle headers and can also be built as a standalone package consumer.

For multiple independently loaded modules, see the generic contract and two
real test plugins in `test/plugin_contract.hpp`, `test/multi_plugin.cpp` and
`test/multi_plugin_host.cpp`. For the explicit CPU/offscreen/custom-loader API,
see [External framework integration](../../docs/external-framework-integration.md).
