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
CIRCLE_RENDERER=raster SDL_VIDEODRIVER=dummy \
    ./build/standalone-app/circle-standalone-app --smoke-test
```
