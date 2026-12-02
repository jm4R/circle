#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

SKIA_BUILD_SUFFIX="-wasm"
# Skia's DEPS pin an emsdk checkout; bin/activate-emsdk installs the matching
# release into it. Circle's wasm toolchain reuses the same emsdk.
SKIA_EMSDK="${SKIA_SOURCE}/third_party/externals/emsdk"

prepare_platform() {
    echo "==> Activating emsdk..."
    cd "${SKIA_SOURCE}"
    "${PYTHON}" bin/activate-emsdk
}

# is_canvaskit=true selects Skia's single-threaded wasm configuration; the
# default wasm configuration compiles with -pthread, which would force every
# Circle application to be served with cross-origin isolation headers.
platform_gn_args() {
    local args="$1"
    args+='target_cpu="wasm" '
    args+="skia_emsdk_dir=\"${SKIA_EMSDK}\" "
    args+='is_canvaskit=true '
    args+='werror=false '
    args+='skia_enable_ganesh=true '
    args+='skia_enable_graphite=false '
    args+='skia_use_gl=true '
    args+='skia_use_webgl=true '
    args+='skia_use_webgpu=false '
    args+='skia_use_dawn=false '
    args+='skia_use_angle=false '
    args+='skia_use_vulkan=false '
    args+='skia_enable_svg=true '
    args+='skia_enable_pdf=false '
    args+='skia_enable_skottie=false '
    args+='skia_enable_tools=false '
    args+='skia_use_expat=true '
    args+='skia_use_freetype=true '
    args+='skia_use_fontconfig=false '
    args+='skia_enable_fontmgr_custom_embedded=true '
    args+='skia_enable_fontmgr_custom_directory=false '
    args+='skia_enable_fontmgr_custom_empty=false '
    args+='skia_use_harfbuzz=false '
    args+='skia_use_icu=false '
    args+='skia_use_client_icu=false '
    args+='skia_use_libgrapheme=false '
    args+='skia_use_icu4x=false '
    args+='skia_use_wuffs=true '
    args+='skia_use_zlib=true '
    args+='skia_use_dng_sdk=false '
    args+='skia_use_piex=false '
    args+='skia_use_lua=false '
    args+='skia_use_system_expat=false '
    args+='skia_use_system_freetype2=false '
    args+='skia_use_system_libjpeg_turbo=false '
    args+='skia_use_system_libpng=false '
    args+='skia_use_system_libwebp=false '
    args+='skia_use_system_zlib=false '
    echo "${args}"
}

main wasm
