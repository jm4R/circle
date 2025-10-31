#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

# --- Configuration ---
SKIA_VERSION="${SKIA_VERSION:-chrome/m148}"
SKIA_DIR="${PROJECT_DIR}/third_party/skia"
SKIA_SOURCE="${SKIA_DIR}/source"
SKIA_BUILD_DIR="${SKIA_DIR}/out"
SKIA_INSTALL="${SKIA_DIR}/install"
BUILD_TYPE="${BUILD_TYPE:-Release}"
NUM_JOBS="${NUM_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

# --- Platform detection ---
detect_platform() {
    case "$(uname -s)" in
        Linux*)  PLATFORM="linux" ;;
        Darwin*) PLATFORM="macos" ;;
        MINGW*|MSYS*|CYGWIN*) PLATFORM="windows" ;;
        *) echo "ERROR: Unsupported platform: $(uname -s)"; exit 1 ;;
    esac
    echo "==> Platform: ${PLATFORM}"
}

# --- depot_tools ---
setup_depot_tools() {
    local depot_tools_dir="${SKIA_DIR}/depot_tools"
    if [ ! -d "${depot_tools_dir}" ]; then
        echo "==> Cloning depot_tools..."
        git clone --depth 1 https://chromium.googlesource.com/chromium/tools/depot_tools.git "${depot_tools_dir}"
    fi
    export PATH="${depot_tools_dir}:${PATH}"
}

# --- Skia source ---
setup_skia_source() {
    if [ ! -d "${SKIA_SOURCE}/.git" ]; then
        echo "==> Cloning Skia (${SKIA_VERSION})..."
        mkdir -p "${SKIA_SOURCE}"
        git clone https://skia.googlesource.com/skia.git "${SKIA_SOURCE}"
    fi
    cd "${SKIA_SOURCE}"
    git fetch --all --tags
    git checkout "${SKIA_VERSION}"
    echo "==> Syncing Skia dependencies..."
    python3 tools/git-sync-deps
}

# --- GN args ---
generate_gn_args() {
    local args=""

    # Build type
    if [ "${BUILD_TYPE}" = "Release" ]; then
        args+='is_official_build=true is_debug=false '
    else
        args+='is_official_build=false is_debug=true '
    fi

    # Core features (Flutter-like)
    args+='skia_enable_ganesh=true '
    args+='skia_enable_graphite=false '
    args+='skia_enable_svg=true '
    args+='skia_use_harfbuzz=true '
    args+='skia_use_icu=true '
    args+='skia_use_expat=true '
    args+='skia_enable_pdf=false '
    args+='skia_enable_skottie=false '
    args+='skia_enable_tools=false '

    # Bundle third-party deps for reproducibility
    args+='skia_use_system_freetype2=false '
    args+='skia_use_system_harfbuzz=false '
    args+='skia_use_system_icu=false '
    args+='skia_use_system_libjpeg_turbo=false '
    args+='skia_use_system_libpng=false '
    args+='skia_use_system_libwebp=false '
    args+='skia_use_system_zlib=false '
    args+='skia_use_system_expat=false '

    # Platform-specific GPU backends
    case "${PLATFORM}" in
        linux)
            args+='skia_use_gl=true '
            args+='skia_use_vulkan=true '
            args+='skia_use_metal=false '
            args+='skia_use_direct3d=false '
            args+='skia_use_freetype=true '
            args+='skia_use_fontconfig=true '
            args+='skia_use_x11=true '
            args+='skia_use_dng_sdk=false '
            args+='skia_use_sfntly=false '
            ;;
        macos)
            args+='skia_use_gl=true '
            args+='skia_use_vulkan=false '
            args+='skia_use_metal=true '
            args+='skia_use_direct3d=false '
            args+='skia_use_freetype=true '
            args+='skia_use_fontconfig=false '
            args+='skia_use_dng_sdk=false '
            args+='skia_use_sfntly=false '
            ;;
        windows)
            args+='skia_use_gl=true '
            args+='skia_use_vulkan=true '
            args+='skia_use_metal=false '
            args+='skia_use_direct3d=true '
            args+='skia_use_freetype=true '
            args+='skia_use_fontconfig=false '
            args+='skia_use_dng_sdk=false '
            args+='skia_use_sfntly=false '
            ;;
    esac

    echo "${args}"
}

# --- Build ---
build_skia() {
    cd "${SKIA_SOURCE}"
    local gn_args
    gn_args=$(generate_gn_args)

    echo "==> Configuring Skia..."
    echo "    GN args: ${gn_args}"

    bin/gn gen "${SKIA_BUILD_DIR}" --args="${gn_args}"

    echo "==> Building Skia (${NUM_JOBS} jobs)..."
    ninja -C "${SKIA_BUILD_DIR}" -j "${NUM_JOBS}" skia modules/svg
}

# --- Install ---
install_skia() {
    echo "==> Installing Skia to ${SKIA_INSTALL}..."
    rm -rf "${SKIA_INSTALL}"
    mkdir -p "${SKIA_INSTALL}/lib/cmake/skia"

    cd "${SKIA_SOURCE}"

    # Copy main library
    cp "${SKIA_BUILD_DIR}/libskia.a" "${SKIA_INSTALL}/lib/"

    # Copy SVG module library if exists
    if [ -f "${SKIA_BUILD_DIR}/libsvg.a" ]; then
        cp "${SKIA_BUILD_DIR}/libsvg.a" "${SKIA_INSTALL}/lib/"
    fi
    # Alternative name
    if [ -f "${SKIA_BUILD_DIR}/obj/modules/svg/libsvg.a" ]; then
        cp "${SKIA_BUILD_DIR}/obj/modules/svg/libsvg.a" "${SKIA_INSTALL}/lib/"
    fi

    # Copy public headers (preserve directory structure from Skia root)
    # 1. Main public headers
    find include -name '*.h' | while read -r header; do
        mkdir -p "${SKIA_INSTALL}/${header%/*}"
        cp "${header}" "${SKIA_INSTALL}/${header}"
    done

    # 2. Module headers (referenced by Skia's own public headers)
    local modules=(
        skcms
        svg
        skshaper
        skresources
        skparagraph
        skunicode
    )
    for mod in "${modules[@]}"; do
        if [ -d "modules/${mod}" ]; then
            find "modules/${mod}" -name '*.h' | while read -r header; do
                mkdir -p "${SKIA_INSTALL}/${header%/*}"
                cp "${header}" "${SKIA_INSTALL}/${header}"
            done
        fi
    done

    # Generate CMake config
    generate_cmake_config

    echo "==> Skia installed successfully!"
    echo "    Install dir: ${SKIA_INSTALL}"
    echo "    Use -Dskia_DIR=${SKIA_INSTALL}/lib/cmake/skia in CMake"
}

# --- CMake config generation ---
generate_cmake_config() {
    cat > "${SKIA_INSTALL}/lib/cmake/skia/skiaConfig.cmake" << 'CMAKEOF'
if(TARGET skia::skia)
    return()
endif()

get_filename_component(SKIA_INSTALL_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

# Main skia library
add_library(skia::skia STATIC IMPORTED)
set_target_properties(skia::skia PROPERTIES
    IMPORTED_LOCATION "${SKIA_INSTALL_DIR}/lib/libskia.a"
)
target_include_directories(skia::skia INTERFACE "${SKIA_INSTALL_DIR}")

# SVG module (optional)
if(EXISTS "${SKIA_INSTALL_DIR}/lib/libsvg.a")
    add_library(skia::svg STATIC IMPORTED)
    set_target_properties(skia::svg PROPERTIES
        IMPORTED_LOCATION "${SKIA_INSTALL_DIR}/lib/libsvg.a"
    )
    target_link_libraries(skia::svg INTERFACE skia::skia)
    target_include_directories(skia::svg INTERFACE "${SKIA_INSTALL_DIR}")
endif()

# Platform-specific system dependencies
find_package(Threads REQUIRED)
target_link_libraries(skia::skia INTERFACE Threads::Threads ${CMAKE_DL_LIBS})

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(skia::skia INTERFACE
        GL
        fontconfig
        freetype
    )
    find_package(Vulkan QUIET)
    if(Vulkan_FOUND)
        target_link_libraries(skia::skia INTERFACE Vulkan::Vulkan)
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    target_link_libraries(skia::skia INTERFACE
        "-framework CoreFoundation"
        "-framework CoreGraphics"
        "-framework CoreText"
        "-framework Metal"
        "-framework MetalKit"
        "-framework IOKit"
        "-framework IOSurface"
        "-framework ApplicationServices"
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(skia::skia INTERFACE
        opengl32
        user32
        gdi32
        d3d12
        dxgi
        d3dcompiler
    )
endif()
CMAKEOF
}

# --- Main ---
main() {
    echo "============================================"
    echo " Building Skia for circle project"
    echo " Version: ${SKIA_VERSION}"
    echo " Build type: ${BUILD_TYPE}"
    echo "============================================"

    detect_platform
    setup_depot_tools
    setup_skia_source
    build_skia
    install_skia

    echo ""
    echo "============================================"
    echo " Done! Add to your CMake configure command:"
    echo "   -Dskia_DIR=${SKIA_INSTALL}/lib/cmake/skia"
    echo "============================================"
}

main "$@"
