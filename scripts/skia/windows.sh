#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

SKIA_PATCH="skia-windows-copy-python.patch"
SKIA_LIBRARY_PREFIX=""
SKIA_LIBRARY_SUFFIX=".lib"
SKIA_NINJA+=".exe"
# Windows ICU loads its data from icudtl.dat at run time.
SKIA_TARGETS+=(third_party/icu:icudata)

platform_gn_args() {
    local args
    args=$(desktop_gn_args "$1")

    if [ -n "${SKIA_CLANG_WIN:-}" ]; then
        local clang_win
        clang_win=$(cygpath -am "${SKIA_CLANG_WIN}")
        if [ ! -f "${clang_win}/bin/clang-cl.exe" ] || [ ! -f "${clang_win}/bin/lld-link.exe" ]; then
            echo "ERROR: SKIA_CLANG_WIN must point to an LLVM installation with clang-cl and lld-link." >&2
            return 1
        fi
        args+="clang_win=\"${clang_win}\" is_trivial_abi=false "
    fi
    # Match the dynamic CRT used by Circle's MSVC presets.
    if [ "${BUILD_TYPE}" = "Release" ]; then
        args+='extra_cflags=["/MD"] '
    else
        args+='extra_cflags=["/MDd"] '
    fi
    args+='skia_use_gl=true '
    args+='skia_use_vulkan=false '
    args+='skia_use_metal=false '
    args+='skia_use_direct3d=false '
    args+='skia_use_freetype=true '
    args+='skia_use_fontconfig=false '
    args+='skia_use_dng_sdk=false '
    echo "${args}"
}

skia_gn() {
    # Skia's .gn defaults to python3, which can resolve to the Store stub.
    local python_path
    python_path=$(command -v "${PYTHON}")
    bin/gn "$@" --script-executable="$(cygpath -am "${python_path}")"
}

main windows
