# circle

The Modern C++ 2D UI renderer

## Features

- **Modern Rendering**: Uses Skia for high-quality 2D graphics
- **SDL3 Integration**: Window management and event handling via SDL3
- **Declarative UI**: Build UIs with a declarative syntax
- **Reactive Properties**: Automatic UI updates with property bindings
- **Cross-platform**: Works on Linux, Windows, macOS, and WebAssembly

## Rendering Backend

This project uses **Skia** for rendering, providing:
- High-quality anti-aliased graphics
- Advanced gradients and effects
- Hardware acceleration support
- Consistent rendering across platforms

SDL3 is used for:
- Window creation and management
- Event handling (keyboard, mouse, etc.)
- Timer management

See [SKIA_INTEGRATION.md](SKIA_INTEGRATION.md) for setup details.

## Building and installing

### Quick Start

```bash
./build_with_skia.sh
```

### Manual build

```bash
cmake --preset release
cmake --build build/release
```

Skia must be built first with `./scripts/build_skia.sh`. The presets point
Circle at the resulting package automatically.

### User-local installation on Linux

Do not run the install step with `sudo`. Choose a user-owned prefix when
installing instead:

```bash
cmake --install build/release --prefix "$HOME/.local"
```

The prefix is intentionally not forced by Circle. Distribution packagers,
system administrators, CI jobs, and individual users can therefore select an
appropriate location at install time.

### Using an installed Circle package

```cmake
find_package(circle CONFIG REQUIRED)

add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE circle::core)
```

The installed shared library contains the SDL3 and Skia code needed by Circle,
so applications do not install or discover separate SDL3 or Skia CMake
packages. The header-only `reactive-cpp` dependency is installed with Circle
because its headers are part of Circle's public API.

### Requirements

- C++20 compiler
- CMake 3.21+
- Skia (only when building Circle itself)

SDL3 is downloaded and built statically as part of Circle.

## Documentation

- [SKIA_INTEGRATION.md](SKIA_INTEGRATION.md) - Skia setup and integration details
- [CHANGES_SUMMARY.md](CHANGES_SUMMARY.md) - Complete list of changes for Skia integration
