# Versions and compatibility

Circle uses version numbers of the form `major.minor.patch`.

| Change | Before 1.0 | From 1.0 |
| --- | --- | --- |
| Patch, 0.1.0 to 0.1.1 | Fixes only. Your code compiles and behaves as documented. | The same |
| Minor, 0.1 to 0.2 | May remove or change API. The [changelog](../CHANGELOG.md) says what to do. | Adds API, removes none |
| Major | - | May remove API |

`find_package(circle 0.1)` accepts any 0.1.x and no other minor version. In code,
`circle/version.hpp` has the macros `CIRCLE_VERSION_MAJOR`, `_MINOR` and `_PATCH`,
`circle::header_version` and, for the loaded library, `circle::library_version()`.

## What the rules cover

The public API is everything in `include/circle` that is not in the `detail` namespace
or a `detail/` directory, and the CMake target `circle::core`. The following can change
in any version:

- names in `circle::detail` and in files under `src/`,
- names in `circle::experimental` and headers in `circle/experimental/`,
- exact pixels: colors, sizes and animation of the built-in themes, text rendering,
- texts of diagnostics,
- the Skia, SDL and reactive-cpp versions that Circle is built with.

Behavior that differs from Qt Quick without being documented is treated as a bug, so a
patch may correct it.

## Binary compatibility

There is none between versions: rebuild your application when you update Circle. On Linux
and macOS the name of the library contains the full version, so that a program cannot
load another one. A
plugin and its host have to use the same Circle library and its headers; see
[plugins in shared libraries](user-guide.md#plugins-in-shared-libraries) and
[shared library exports](architecture.md#shared-library-exports).

## Removing API

Before 1.0, a name may disappear without a period in which both names work. The
changelog names the replacement.
