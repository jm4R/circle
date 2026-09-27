# External SDL/OpenGL host

This example is deliberately not a `circle::window` application. SDL owns the
native window, OpenGL context, event queue and swap operation. Circle receives:

- a platform-neutral `circle::runtime` advanced by the host clock;
- a `circle::scene` subclass that forwards cursor and IME services;
- input translated by the optional SDL adapter;
- a borrowed OpenGL context descriptor and the current default framebuffer.

It exercises resize and DPR changes, text input/IME, popups, an item layer, a
GPU glow, a timer, and an animation. The GL save/restore callbacks preserve the
state used by this small host; a real engine should preserve every additional
state value that its own renderer relies on.

Build it with the repository:

```sh
cmake --preset debug
cmake --build build/debug --target circle-external-sdl-host
./build/debug/examples/external-sdl-host/circle-external-sdl-host
```

Pass `--smoke-test` to render and present one frame, then shut down cleanly.
This is useful for automated native-GL integration checks.

The source includes only installed Circle headers. It can also be used as a
standalone package consumer when Circle and an SDL3 CMake package are installed:

```sh
cmake -S examples/external-sdl-host -B build/external-host \
  -DCMAKE_PREFIX_PATH="/path/to/circle;/path/to/SDL3"
cmake --build build/external-host
```

See [External framework integration](../../docs/external-framework-integration.md)
for the ownership, threading, event-loop and shutdown contracts.
