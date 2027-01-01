# Circle

**A modern C++ UI library with the feel of Qt Quick.** Circle brings QML's
reactive properties, bindings, anchors, layouts and controls to plain C++20,
renders them with [Skia](https://skia.org) and runs them in SDL3 windows, in
the browser through WebAssembly, or inside another framework's window.

Branch | Linux and browsers | Windows, macOS and Android
:---: | --- | ---
[`master`](https://github.com/jm4R/circle/tree/master) | [![CI](https://github.com/jm4R/circle/actions/workflows/build.yml/badge.svg?branch=master)](https://github.com/jm4R/circle/actions/workflows/build.yml?query=branch%3Amaster) | [![CI](https://github.com/jm4R/circle/actions/workflows/platform-builds.yml/badge.svg?branch=master)](https://github.com/jm4R/circle/actions/workflows/platform-builds.yml?query=branch%3Amaster)
[`develop`](https://github.com/jm4R/circle/tree/develop) | [![CI](https://github.com/jm4R/circle/actions/workflows/build.yml/badge.svg?branch=develop)](https://github.com/jm4R/circle/actions/workflows/build.yml?query=branch%3Adevelop) | [![CI](https://github.com/jm4R/circle/actions/workflows/platform-builds.yml/badge.svg?branch=develop)](https://github.com/jm4R/circle/actions/workflows/platform-builds.yml?query=branch%3Adevelop)

<p align="center">
  <img src="docs/images/widget-gallery.png" alt="Circle widget gallery with buttons, check boxes, radio buttons and switches" width="49%">
  <img src="docs/images/music-player.png" alt="Music player demo with album art, equalizer and a filterable playlist" width="49%">
</p>
<p align="center">
  <sub>The <a href="examples/controls/controls.cpp">widget gallery</a> and the
  <a href="examples/demo/demo.cpp">music player demo</a> from <code>examples/</code>.</sub>
</p>

## A taste of Circle

Describe a UI declaratively, much like a QML file:

```cpp
#include <circle/all.hpp>

#include <cmath>
#include <string>

COMPONENT(circle::column_layout, volume_panel)
{
    DECLARE(circle::slider, volume);

    BODY(volume_panel)
    {
        CHILD(circle::slider, volume)
        {
            obj.layout().fill_width = true;
            obj.value = 0.5f;
        }
        CHILD(circle::label, caption)
        {
            obj.text =
                BIND((root->volume->value, v),
                     "Volume: " + std::to_string(std::lround(v * 100)) + "%");
        }
        CHILD(circle::button, reset)
        {
            obj.text = "Reset";
            obj.clicked += SLOT
            {
                root->volume->value = 0.5f;
            };
        }
    }
};

int main()
{
    circle::application app;
    circle::window view{360, 180};
    view.title = "Hello, Circle";

    auto panel = view.content_item()->add<volume_panel>();
    panel->anchors.fill(view.content_item());
    panel->anchors.margins = 24;

    view.show();
    return app.exec();
}
```

The label follows the slider through a binding, just like a QML property
binding, and `SLOT` plays the role of an `onClicked` handler. The [declarative DSL](docs/user-guide.md#declarative-dsl) is a thin
layer over ordinary C++ objects, so the same UI can also be built imperatively:

```cpp
#include <circle/all.hpp>

#include <cmath>
#include <string>

int main()
{
    circle::application app;
    circle::window view{360, 180};
    view.title = "Hello, Circle";

    auto layout = view.content_item()->add<circle::column_layout>();
    layout->anchors.fill(view.content_item());
    layout->anchors.margins = 24;

    auto volume = layout->add<circle::slider>();
    volume->layout().fill_width = true;
    volume->value = 0.5f;

    auto caption = layout->add<circle::label>();
    caption->text =
        BIND((volume->value, v),
             "Volume: " + std::to_string(std::lround(v * 100)) + "%");

    auto reset = layout->add<circle::button>();
    reset->text = "Reset";
    reset->clicked += [volume]() mutable { volume->value = 0.5f; };

    view.show();
    return app.exec();
}
```

Both programs produce this window:

<p align="center">
  <img src="docs/images/hello-circle.png" alt="A slider, a label reading Volume: 50% and a Reset button" width="360">
</p>

## Features

- **Qt Quick concepts in C++**: observable properties, bindings, signals,
  anchors, positioners, Row/Column/Grid layouts, repeaters, list views and
  loaders, named after their Qt Quick counterparts.
- **Controls**: buttons, check boxes, switches, text fields and areas,
  sliders, spin boxes, combo boxes, menus and menu bars, dialogs, drawers,
  tool bars, tab bars, tooltips and scroll bars, with light and dark themes.
- **Animation**: animations of numbers, colors and your own types, sequential and
  parallel groups, Behavior and transitions.
- **Effects**: layers, MultiEffect, shadows, glows, gradients, opacity masks and
  custom SkSL shader effects, rendered by Skia on OpenGL or on the CPU.
- **International text**: HarfBuzz shaping, ICU segmentation, bidirectional
  text and font fallback on native platforms. WebAssembly builds use a simpler
  layout without them.
- **Cross-platform**: Linux, Windows, macOS and WebAssembly, plus the Android
  library, all built in CI.
- **Embeddable**: drive Circle from your own event loop and render into a host's
  OpenGL context or CPU framebuffer.

## Documentation

- [User guide: setup, imperative API, DSL and components](docs/user-guide.md)
- [Circle for QML developers: similarities, differences and coverage](docs/qml-guide.md)
- [Platform builds: Linux, Windows, macOS and Android](docs/platform-builds.md)
- [Integrating Circle with an external framework](docs/external-framework-integration.md)
- [Gallery of controls with live properties and code](examples/gallery/gallery.cpp)
- [Markdown reader](examples/markdown/markdown.cpp)
- [Interactive API showcase in the demo](examples/demo/README.md)
- [Architecture: contributor contracts and implementation](docs/architecture.md)
- [Missing features and roadmap](docs/roadmap.md)
- [Changelog](CHANGELOG.md) and [versions and compatibility](docs/versioning.md)

## Quick start

```bash
./scripts/build_skia.sh
cmake --preset release
cmake --build build/release
build/release/examples/controls/circle-controls
```

Building Skia takes a while the first time. SDL3 and reactive-cpp are fetched
automatically. See below for WebAssembly and installation, and
[Platform builds](docs/platform-builds.md) for Windows, macOS and Android.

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

Circle renders with Skia's Ganesh backend on OpenGL (WebGL 2 in the browser)
and falls back to Skia's CPU raster backend. SDL3 provides windows and input;
timers and animation scheduling belong to Circle's platform-neutral runtime.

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
`http://localhost:8000/gallery/circle-gallery.html`, where `#slider` at the end opens
one control. Rendering uses Skia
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

### Licenses

Circle is distributed under the terms of [LICENSE.txt](LICENSE.txt). Its library
contains Skia, FreeType, HarfBuzz, ICU, SDL and other software with its own
licenses. The installed package collects them in
`share/licenses/circle/THIRD-PARTY-NOTICES.txt`. Include that file with every
application you distribute. WebAssembly applications also contain SDL3 and the
runtime libraries of Emscripten, whose licenses come with the Emscripten SDK.

### Requirements

- C++20 compiler
- CMake 3.21+
- Skia (only when building Circle itself)

Native builds download and build SDL3 statically as part of Circle. WebAssembly
builds use the SDL3 system port supplied by Emscripten.
