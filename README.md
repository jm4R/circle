# circle

The Modern C++ 2D UI renderer

## Features

- **Modern Rendering**: Uses Skia for high-quality 2D graphics
- **SDL3 Integration**: Window management and event handling via SDL3
- **Declarative UI**: Build UIs with a declarative syntax
- **Reactive Properties**: Automatic UI updates with property bindings
- **Cross-platform**: Works on Linux, Windows, macOS, and WebAssembly

## Documentation

- [User guide: setup, imperative API, DSL and components](docs/user-guide.md)
- [Architecture: contributor contracts and implementation](docs/architecture.md)
- [Circle for QML developers: similarities, differences and coverage](docs/qml-guide.md)
- [Missing features and roadmap](docs/roadmap.md)
- [Interactive API showcase in the demo](examples/demo/README.md)
- [Integrating Circle with an external framework](docs/external-framework-integration.md)
- [Historical implementation plans](docs/history/README.md)

## Rendering Backend

This project uses **Skia** for rendering, providing:
- High-quality anti-aliased graphics
- Advanced gradients and effects
- Hardware acceleration support
- Consistent rendering across platforms

SDL3 is used for:
- Window creation and management
- Event handling (keyboard, mouse, etc.)

Timers and animation scheduling belong to Circle's platform-neutral runtime.

## Building and installing

### Manual build

```bash
cmake --preset release
cmake --build build/release
```

Skia must be built first with `./scripts/build_skia.sh`. The presets point
Circle at the resulting package automatically.
For Windows toolchain setup and installation, see
[Platform builds](docs/platform-builds.md#windows).

### WebAssembly (Emscripten)

```bash
bash scripts/skia/wasm.sh
cmake --preset wasm-release
cmake --build build/wasm-release
```

The wasm Skia build goes to `third_party/skia/install-wasm` and installs the
emsdk version pinned by Skia (`third_party/skia/source/third_party/externals/emsdk`).
The `wasm-*` presets compile Circle with that same emsdk unless `EMSDK` points
to another one; Skia and Circle must use the same Emscripten release. SDL3
comes from Emscripten's `-sUSE_SDL=3` system port.

Examples are emitted as `.html` + `.js` + `.wasm` from a minimal full-page
template ([examples/shell.html](examples/shell.html), passed to the linker with
`--shell-file`; applications can use their own). They must be served over HTTP,
e.g. `python3 -m http.server -d build/wasm-release/examples`, then open
`http://localhost:8000/controls/circle-controls.html`. Rendering uses Skia
Ganesh on WebGL 2 (falling back to raster).

In the browser, `application::exec()` hands the loop to
`emscripten_set_main_loop` and runs one frame per `requestAnimationFrame`, so
it never returns: `main()` is unwound without destroying its locals, which keeps
the application and its windows alive. `application::quit()` stops the loop and
exits the wasm program: atexit handlers and static destructors run and
`Module.onExit` is called, but `main()`'s locals are never destroyed. Other
limitations:

- A page has a single canvas, so only one Circle window can exist; creating a
  second one throws. Popups and dialogs are in-window overlays.
- The Catch2 test suite is not built for Emscripten. Instead,
  `ctest --test-dir build/wasm-release` runs a browser smoke test for both
  renderers through `emrun` in headless Chromium, when one is installed.
- The wasm build can be installed as a CMake package. It bundles the exact
  `libskia.a` used to build Circle; SDL3 remains supplied by the Emscripten
  system port.

### User-local installation on Linux

Do not run the install step with `sudo`. Choose a user-owned prefix when
installing instead:

```bash
cmake --install build/release --prefix "$HOME/.local"
```

Install the WebAssembly package under a separate prefix:

```bash
cmake --install build/wasm-release --prefix "$HOME/.local/circle-wasm"
```

Keeping the prefixes separate prevents the WebAssembly package from
overwriting the native Circle package. Point an Emscripten consumer at it with
`-DCMAKE_PREFIX_PATH="$HOME/.local/circle-wasm"`.

The prefix is intentionally not forced by Circle. Distribution packagers,
system administrators, CI jobs, and individual users can therefore select an
appropriate location at install time.

### Using an installed Circle package

```cmake
find_package(circle CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE circle::core)
```

The native installed shared library contains the SDL3 and Skia code needed by
Circle. The WebAssembly package installs static `circle-core`, bundles its
matching `libskia.a`, and resolves SDL3 from the active Emscripten toolchain.
Applications do not discover a separate Skia package. The header-only
`reactive-cpp` dependency is installed with Circle because its headers are
part of Circle's public API.

### Requirements

- C++20 compiler
- CMake 3.21+
- Skia (only when building Circle itself)

Native builds download and build SDL3 statically as part of Circle. WebAssembly
builds use the SDL3 system port supplied by Emscripten.
