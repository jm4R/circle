#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

platform_gn_args() {
    local args
    args=$(desktop_gn_args "$1")

    args+='skia_use_gl=true '
    args+='skia_use_vulkan=false '
    args+='skia_use_metal=true '
    args+='skia_use_direct3d=false '
    args+='skia_use_freetype=true '
    args+='skia_use_fontconfig=false '
    args+='skia_use_dng_sdk=false '
    echo "${args}"
}

main macos
