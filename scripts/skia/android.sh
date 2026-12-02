#!/usr/bin/env bash
set -euo pipefail

source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

SKIA_ANDROID_ABI="${SKIA_ANDROID_ABI:-arm64-v8a}"
SKIA_ANDROID_API="${SKIA_ANDROID_API:-26}"
SKIA_BUILD_SUFFIX="-android-${SKIA_ANDROID_ABI}"

platform_gn_args() {
    local args="$1"
    local ndk="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
    if [ -z "${ndk}" ] || [ ! -d "${ndk}/toolchains/llvm/prebuilt" ]; then
        echo "ERROR: Set ANDROID_NDK_HOME (or ANDROID_NDK_ROOT) to an Android NDK." >&2
        exit 1
    fi

    local target_cpu
    case "${SKIA_ANDROID_ABI}" in
        arm64-v8a) target_cpu="arm64" ;;
        armeabi-v7a) target_cpu="arm" ;;
        x86) target_cpu="x86" ;;
        x86_64) target_cpu="x64" ;;
        *) echo "ERROR: Unsupported SKIA_ANDROID_ABI: ${SKIA_ANDROID_ABI}" >&2; exit 1 ;;
    esac

    args+='target_os="android" '
    args+="target_cpu=\"${target_cpu}\" "
    args+="ndk=\"${ndk}\" "
    args+="ndk_api=${SKIA_ANDROID_API} "
    args+='werror=false '
    args+='skia_enable_ganesh=true '
    args+='skia_enable_graphite=false '
    args+='skia_enable_svg=true '
    args+='skia_enable_pdf=false '
    args+='skia_enable_skottie=false '
    args+='skia_enable_tools=false '
    args+='skia_use_gl=true '
    args+='skia_use_vulkan=false '
    args+='skia_use_metal=false '
    args+='skia_use_direct3d=false '
    args+='skia_use_freetype=true '
    args+='skia_use_fontconfig=false '
    args+='skia_enable_fontmgr_android=true '
    args+='skia_use_harfbuzz=true '
    args+='skia_use_icu=true '
    args+='skia_use_expat=true '
    args+='skia_use_dng_sdk=false '
    args+='skia_use_system_freetype2=false '
    args+='skia_use_system_harfbuzz=false '
    args+='skia_use_system_icu=false '
    args+='skia_use_system_libjpeg_turbo=false '
    args+='skia_use_system_libpng=false '
    args+='skia_use_system_libwebp=false '
    args+='skia_use_system_zlib=false '
    args+='skia_use_system_expat=false '
    echo "${args}"
}

main android
