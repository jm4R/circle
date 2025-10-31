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

## Building

### Quick Start

```bash
./build_with_skia.sh
```

### Manual Build

```bash
mkdir build
cd build
cmake ..
make
```

### Requirements

- C++17 compiler
- CMake 3.21+
- SDL3
- SDL3_ttf
- SDL3_image
- Skia (optional, falls back to SDL3 rendering)

## Documentation

- [SKIA_INTEGRATION.md](SKIA_INTEGRATION.md) - Skia setup and integration details
- [CHANGES_SUMMARY.md](CHANGES_SUMMARY.md) - Complete list of changes for Skia integration