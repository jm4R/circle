# Standalone Circle application

This is a standalone consumer project. It is intentionally not included from
Circle's top-level `CMakeLists.txt`: configuration must use an installed Circle
package, just like an unrelated application would.

From the Circle repository root:

```sh
cmake --preset release
cmake --build build/release
cmake --install build/release --prefix "$PWD/install"

cmake -S examples/standalone-app -B build/standalone-app \
    -DCMAKE_PREFIX_PATH="$PWD/install"
cmake --build build/standalone-app
./build/standalone-app/circle-standalone-app
```

When Circle is installed under `~/.local`, the included Linux presets can be
used from the standalone project directory:

```sh
cd examples/standalone-app
cmake --preset debug
cmake --build --preset debug
./build/debug/circle-standalone-app
```

For a headless smoke test on Linux:

```sh
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy \
    ./build/standalone-app/circle-standalone-app --smoke-test
```

## WebAssembly

The installed WebAssembly package contains Circle's static library and the
exact `libskia.a` used to build it. SDL3 comes from the Emscripten system port,
so the consumer must use the same Emscripten toolchain as Circle and Skia.

Build and install Circle from the repository root:

```sh
SKIA_TARGET=wasm ./scripts/build_skia.sh
cmake --preset wasm-release
cmake --build build/wasm-release
cmake --install build/wasm-release
```

Then configure the standalone consumer exclusively through the installed CMake
package:

```sh
cd examples/standalone-app
cmake --preset wasm-release
cmake --build --preset wasm-release
python3 -m http.server -d build/wasm-release
```

Open <http://localhost:8000/circle-standalone-app.html>. The build produces the
HTML launcher, JavaScript glue, and WebAssembly module in
`examples/standalone-app/build/wasm-release`.
