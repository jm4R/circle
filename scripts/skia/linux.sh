#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

SKIA_PATCH="skia-linux-dual-gl.patch"

platform_gn_args() {
    local args
    args=$(desktop_gn_args "$1")

    args+='skia_use_gl=true '
    args+='skia_use_vulkan=false '
    args+='skia_use_metal=false '
    args+='skia_use_direct3d=false '
    args+='skia_use_freetype=true '
    args+='skia_use_fontconfig=true '
    args+='skia_use_x11=true '
    args+='skia_use_dng_sdk=false '
    echo "${args}"
}

verify_skia_archive() {
    local installed_skia="$1"
    nm -g --defined-only "${installed_skia}" | grep GrGLMakeGLXInterface >/dev/null
    nm -g --defined-only "${installed_skia}" | grep GrGLMakeEGLInterface >/dev/null
}

main linux
