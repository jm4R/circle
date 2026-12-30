# AGENTS.md

Circle is a C++ 2D UI library (Skia + SDL3) with an API modeled on Qt Quick/QML — see
[README.md](README.md) for the project overview and [docs/architecture.md](docs/architecture.md)
for contributor architecture. Application usage is in [docs/user-guide.md](docs/user-guide.md),
QML comparisons in [docs/qml-guide.md](docs/qml-guide.md), and missing features/plans in
[docs/roadmap.md](docs/roadmap.md).

## Subsystem guidance

Use the relevant `circle-*` skill from [`.agents/skills/`](.agents/skills/) whenever its
description matches the task. Consult [docs/architecture.md](docs/architecture.md) for
cross-cutting design, and [docs/roadmap.md](docs/roadmap.md) for unresolved decisions and gaps.
Skills route to documentation rather than maintaining duplicate architecture descriptions.

## Build

Circle requires a C++20-capable compiler.

Skia is not fetched automatically and must be built once:

```bash
./scripts/build_skia.sh
```

This is a real Skia build (clones Skia into `third_party/skia`); it takes a while the first
time. It runs the host's script from `scripts/skia/` (or the one named by `SKIA_TARGET`). `SKIA_VERSION`, `BUILD_TYPE`, `NUM_JOBS` env vars override its defaults. Build types are
installed side by side into one prefix (Release in `lib/`, Debug in `debug/lib/`); a Debug
Circle build uses Debug Skia when it is installed and Release Skia otherwise, except on MSVC,
which needs `BUILD_TYPE=Debug` for Debug presets.
`reactive-cpp` and SDL3 are fetched automatically via CPM — no manual step for those.

Then configure and build with a CMake preset (`debug`, `release`, `wasm-debug`, `wasm-release`,
from `CMakePresets.json`):

```bash
cmake --preset debug
cmake --build build/debug
```

The `wasm-*` presets need a separate Skia build, `SKIA_TARGET=wasm ./scripts/build_skia.sh`
(into `third_party/skia/install-wasm`); it also installs the emsdk pinned by Skia, which the
wasm toolchain file uses unless `EMSDK` is set. The Catch2 suite is not built for Emscripten;
`ctest --test-dir build/wasm-debug` runs `test/wasm` (a headless-Chromium smoke test via `emrun`,
registered when Chromium is found). For visual checks, serve `build/wasm-*/examples` over HTTP
and open an example's `.html`.

Platform-specific commands for Windows, macOS, and Android are documented in
[docs/platform-builds.md](docs/platform-builds.md). Desktop Skia builds are native-only; Android
is cross-compiled with the NDK and uses a separate `install-android-<abi>` tree.

## Test

```bash
ctest --test-dir build/debug
```

Tests use Catch2 and are headless by default. To run anything (tests or examples) without a
display — over SSH, in CI, etc. — prefix with:

```bash
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy
```

The display-dependent GPU integration test (`circle-gpu-test`) is opt-in: configure with
`-DCIRCLE_GPU_TEST=ON` to register it with CTest.

## Code style

- C++20. Run `clang-format` on changed C++ files, or otherwise format them exactly according to
  [`.clang-format`](.clang-format).
- Add code comments only when they are especially justified by non-obvious behavior. Otherwise,
  prefer self-explanatory code with precise names for variables (including local variables),
  functions, and other symbols.
- Naming mirrors Qt Quick/QML member names translated to `snake_case` (types, properties,
  signals). If you're adding or renaming a public control/item member, check whether Qt Quick
  already has that member and match its name/type/default/mutability/signal-signature — see the
  "API compatibility rules" section of docs/qml-guide.md before inventing a new name, and check
  "Foundations and unresolved decisions" in docs/roadmap.md before filling a known gap casually.
- Commit messages in this repo are short, imperative, unprefixed subject lines (`git log
  --oneline` for examples) — not Conventional Commits style.
  Name types by their C++ identifiers, e.g. `list_view`.

## Repo hygiene

- `build/*`, `/install`, and `third_party/` are gitignored — they're populated locally by
  `scripts/build_skia.sh` and CMake, never commit into them.
