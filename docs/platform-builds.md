# Platform builds

Circle supports native desktop builds on Linux, Windows, and macOS, plus
cross-compilation of the library for Android. Skia must be built separately for
each target platform.

The scripts in `scripts/skia/` build Release Skia unless `BUILD_TYPE=Debug` is
set. The `scripts/build_skia.sh` launcher still selects the host by default or
accepts an explicit `SKIA_TARGET`. Both build
types install side by side into one prefix, as vcpkg does: Release archives in
`lib/` and Debug archives in `debug/lib/`, with one CMake package for both.
Debug Circle builds link Debug Skia when it is installed and fall back to
Release Skia otherwise. MSVC cannot mix debug and release runtime libraries, so
the `windows-debug` preset needs `BUILD_TYPE=Debug` Skia.

## Linux

```bash
bash scripts/skia/linux.sh
cmake --preset debug
cmake --build build/debug
ctest --test-dir build/debug
```

`SKIA_TARGET=native` is equivalent to `linux` on a Linux host.

## Windows

Install Visual Studio or Visual Studio Build Tools with the **Desktop
development with C++** workload (MSVC and a Windows SDK). Install Git for
Windows, Python 3, CMake, Ninja and LLVM, and make sure they are available
on PATH. For example, install LLVM with `winget install --id LLVM.LLVM -e`.

Open the **x64 Native Tools Command Prompt for VS**, then launch Git Bash
with `"C:\Program Files\Git\bin\bash.exe"` so it inherits the developer
environment. Build Release Skia and Circle:

```bash
SKIA_CLANG_WIN='C:/Program Files/LLVM' bash scripts/skia/windows.sh
cmake --preset windows-release
cmake --build build/windows-release
CIRCLE_RENDERER=raster SDL_VIDEO_DRIVER=dummy ctest --test-dir build/windows-release --output-on-failure
```

Set `SKIA_CLANG_WIN` to the LLVM installation root containing
`bin/clang-cl.exe` and `bin/lld-link.exe`. Skia's
[Windows build instructions](https://skia.org/docs/user/build/#windows)
recommend `clang-cl`. The Circle CMake presets use MSVC. For a Debug build,
set `BUILD_TYPE=Debug` on the Skia command and use `windows-debug` in the
Circle commands.

For a machine-wide Release install, run this from an elevated terminal
in the repository root:

```powershell
cmake --install build/windows-release --prefix "C:/Program Files/Circle"
```

Consumers can set `CMAKE_PREFIX_PATH` to the install prefix when calling
`find_package(circle CONFIG REQUIRED)` and link against `circle::core`.
To run an application, add the install prefix's `bin` directory to PATH or
copy `circle-core.dll` and `icudtl.dat` next to the executable.

Executables and `circle-core.dll` are placed in `build/<preset>/bin`, together
with the `icudtl.dat` file from which Skia's Windows ICU loads its data at run
time. Installing Circle puts `icudtl.dat` next to the installed DLL.

A Windows Skia build is native-only. Cross-building it through Wine or MinGW is
not supported because Skia and Circle are validated with the MSVC toolchain.
The `Platform builds` GitHub Actions workflow provides a reproducible Windows
runner when no Windows machine is available locally.

## macOS

Run on a macOS host with Xcode command-line tools:

```bash
bash scripts/skia/macos.sh
cmake --preset macos-debug
cmake --build build/macos-debug
ctest --test-dir build/macos-debug
```

A macOS build requires Apple's SDK and toolchain, so it cannot be produced or
linked reliably on Linux. Use the macOS job in the `Platform builds` workflow
when no Mac is available.

## Android

Android is cross-compiled with the NDK and can be built on Linux. Set
`ANDROID_NDK_HOME` to an installed NDK. The default ABI is `arm64-v8a` and
the default minimum API is 26.

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk
bash scripts/skia/android.sh
cmake --preset android-arm64-debug
cmake --build build/android-arm64-debug
```

For an x86_64 emulator build:

```bash
SKIA_ANDROID_ABI=x86_64 bash scripts/skia/android.sh
cmake --preset android-x86_64-debug
cmake --build build/android-x86_64-debug
```

`SKIA_ANDROID_API` overrides API 26. Its value must match the
`ANDROID_PLATFORM` used by CMake.

The Android preset builds the Circle shared library and disables desktop
examples and Catch2 tests. Packaging an APK still requires an Android
application module using SDL's Android activity; it is deliberately separate
from the portable library build.

## Continuous integration

The `Platform builds` workflow builds Circle with its examples and runs the
raster test suite on native Windows and macOS runners in Release, and
cross-builds Android/arm64 on Ubuntu. It runs for pushes and pull requests that
touch build inputs and can also be started manually from GitHub Actions.
Release Skia install trees are cached per platform and script revision.
