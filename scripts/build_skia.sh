#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

# --- Configuration ---
SKIA_VERSION="${SKIA_VERSION:-chrome/m148}"
# "native" builds for the host platform, "wasm" for Emscripten/WebAssembly.
SKIA_TARGET="${SKIA_TARGET:-native}"
SKIA_DIR="${PROJECT_DIR}/third_party/skia"
SKIA_SOURCE="${SKIA_DIR}/source"
# Skia's DEPS pin an emsdk checkout; bin/activate-emsdk installs the matching
# release into it. Circle's wasm toolchain reuses the same emsdk.
SKIA_EMSDK="${SKIA_SOURCE}/third_party/externals/emsdk"
if [ "${SKIA_TARGET}" = "wasm" ]; then
    SKIA_BUILD_DIR="${SKIA_DIR}/out-wasm"
    SKIA_INSTALL="${SKIA_DIR}/install-wasm"
else
    SKIA_BUILD_DIR="${SKIA_DIR}/out"
    SKIA_INSTALL="${SKIA_DIR}/install"
fi
BUILD_TYPE="${BUILD_TYPE:-Release}"
# SKIA_INSTALL_ONLY=1 re-runs only the install step from an existing build
# directory, without fetching sources or building.
SKIA_INSTALL_ONLY="${SKIA_INSTALL_ONLY:-0}"
NUM_JOBS="${NUM_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}"

# --- Platform detection ---
detect_platform() {
    if [ "${SKIA_TARGET}" = "wasm" ]; then
        PLATFORM="wasm"
        echo "==> Platform: ${PLATFORM}"
        return
    elif [ "${SKIA_TARGET}" != "native" ]; then
        echo "ERROR: SKIA_TARGET must be native or wasm"; exit 1
    fi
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
    sync_skia_dependencies
}

# googlesource.com intermittently answers the many parallel dependency clones
# with HTTP 5xx; git-sync-deps resumes from what is already checked out.
sync_skia_dependencies() {
    local max_attempts=4
    local attempt
    for attempt in $(seq 1 "${max_attempts}"); do
        if python3 tools/git-sync-deps; then
            return
        fi
        if [ "${attempt}" -lt "${max_attempts}" ]; then
            echo "==> Dependency sync failed (attempt ${attempt}/${max_attempts}), retrying..."
            sleep $((attempt * 15))
        fi
    done
    echo "ERROR: Skia dependency sync failed after ${max_attempts} attempts"
    exit 1
}

apply_circle_patches() {
    if [ "${PLATFORM}" != "linux" ]; then
        return
    fi

    local patch_file="${PROJECT_DIR}/scripts/patches/skia-linux-dual-gl.patch"
    cd "${SKIA_SOURCE}"
    if git apply --reverse --check "${patch_file}" 2>/dev/null; then
        echo "==> Circle Linux GLX/EGL patch already applied"
    elif git apply --check "${patch_file}"; then
        echo "==> Enabling both GLX and EGL interface factories"
        git apply "${patch_file}"
    else
        echo "ERROR: Circle Linux GLX/EGL patch does not apply to ${SKIA_VERSION}"
        echo "       Update scripts/patches/skia-linux-dual-gl.patch for this Skia revision."
        exit 1
    fi
}

# --- emsdk ---
setup_emsdk() {
    echo "==> Activating emsdk..."
    cd "${SKIA_SOURCE}"
    python3 bin/activate-emsdk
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

    if [ "${PLATFORM}" = "wasm" ]; then
        generate_wasm_gn_args "${args}"
        return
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
            args+='skia_use_vulkan=false '
            args+='skia_use_metal=false '
            args+='skia_use_direct3d=false '
            args+='skia_use_freetype=true '
            args+='skia_use_fontconfig=true '
            args+='skia_use_x11=true '
            args+='skia_use_dng_sdk=false '
            ;;
        macos)
            args+='skia_use_gl=true '
            args+='skia_use_vulkan=false '
            args+='skia_use_metal=true '
            args+='skia_use_direct3d=false '
            args+='skia_use_freetype=true '
            args+='skia_use_fontconfig=false '
            args+='skia_use_dng_sdk=false '
            ;;
        windows)
            args+='skia_use_gl=true '
            args+='skia_use_vulkan=false '
            args+='skia_use_metal=false '
            args+='skia_use_direct3d=true '
            args+='skia_use_freetype=true '
            args+='skia_use_fontconfig=false '
            args+='skia_use_dng_sdk=false '
            ;;
    esac

    echo "${args}"
}

# is_canvaskit=true selects Skia's single-threaded wasm configuration; the
# default wasm configuration compiles with -pthread, which would force every
# Circle application to be served with cross-origin isolation headers.
generate_wasm_gn_args() {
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

# --- Build ---
build_skia() {
    cd "${SKIA_SOURCE}"
    local gn_args
    gn_args=$(generate_gn_args)

    echo "==> Configuring Skia..."
    echo "    GN args: ${gn_args}"

    bin/gn gen "${SKIA_BUILD_DIR}" --args="${gn_args}"

    # The depot_tools ninja wrapper on PATH refuses to run until depot_tools
    # is bootstrapped, so use the ninja binary pinned by Skia's DEPS.
    python3 bin/fetch-ninja
    local ninja_binary="third_party/ninja/ninja"
    if [ "${PLATFORM}" = "windows" ]; then
        ninja_binary+=".exe"
    fi

    echo "==> Building Skia (${NUM_JOBS} jobs)..."
    "${ninja_binary}" -C "${SKIA_BUILD_DIR}" -j "${NUM_JOBS}" skia \
        modules/svg modules/skshaper
}

# --- Install ---
install_skia() {
    echo "==> Installing Skia to ${SKIA_INSTALL}..."
    rm -rf "${SKIA_INSTALL}"
    mkdir -p "${SKIA_INSTALL}/lib/cmake/skia"

    cd "${SKIA_SOURCE}"

    # Copy main library
    cp "${SKIA_BUILD_DIR}/libskia.a" "${SKIA_INSTALL}/lib/"

    if [ "${PLATFORM}" = "linux" ]; then
        local installed_skia="${SKIA_INSTALL}/lib/libskia.a"
        nm -g --defined-only "${installed_skia}" | grep GrGLMakeGLXInterface >/dev/null
        nm -g --defined-only "${installed_skia}" | grep GrGLMakeEGLInterface >/dev/null
    fi

    # Copy SVG module library if exists
    if [ -f "${SKIA_BUILD_DIR}/libsvg.a" ]; then
        cp "${SKIA_BUILD_DIR}/libsvg.a" "${SKIA_INSTALL}/lib/"
    fi
    # Alternative name
    if [ -f "${SKIA_BUILD_DIR}/obj/modules/svg/libsvg.a" ]; then
        cp "${SKIA_BUILD_DIR}/obj/modules/svg/libsvg.a" "${SKIA_INSTALL}/lib/"
    fi

    # Text shaping: SkShaper plus, where enabled, SkUnicode, HarfBuzz and ICU
    # (with its embedded data).
    local shaping_libraries=(
        libskshaper.a
        libskunicode_core.a
        libskunicode_icu.a
        libharfbuzz.a
        libicu.a
    )
    for library in "${shaping_libraries[@]}"; do
        if [ -f "${SKIA_BUILD_DIR}/${library}" ]; then
            cp "${SKIA_BUILD_DIR}/${library}" "${SKIA_INSTALL}/lib/"
        fi
    done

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

    # 3. Private source headers that installed module headers include
    local referenced_sources=(
        src/base/SkUTF.h
        src/base/SkMathPriv.h
        src/core/SkChecksum.h
        src/core/SkTHash.h
    )
    for header in "${referenced_sources[@]}"; do
        mkdir -p "${SKIA_INSTALL}/${header%/*}"
        cp "${header}" "${SKIA_INSTALL}/${header}"
    done

    # Generate CMake config
    generate_cmake_config

    echo "==> Skia installed successfully!"
    echo "    Install dir: ${SKIA_INSTALL}"
    echo "    Use -Dskia_DIR=${SKIA_INSTALL}/lib/cmake/skia in CMake"
}

# Defines from Skia's *_public GN configs, plus SK_RELEASE/SK_DEBUG, which
# otherwise follow the consumer's NDEBUG instead of Skia's build type.
skia_public_defines() {
    cd "${SKIA_SOURCE}"
    bin/gn desc "${SKIA_BUILD_DIR}" //:skia defines --blame | awk '
        /^From / { is_public = ($2 ~ /_public$/); next }
        /^ +\(Added by/ { next }
        is_public && NF { print $1 }'
    if [ "${BUILD_TYPE}" = "Release" ]; then
        echo SK_RELEASE
    else
        echo SK_DEBUG
    fi
}

# Public defines of SkShaper and the SkUnicode implementation it links.
skshaper_public_defines() {
    cd "${SKIA_SOURCE}"
    bin/gn desc "${SKIA_BUILD_DIR}" //modules/skshaper:skshaper defines \
        --blame 2>/dev/null | awk '
        /^From / { is_public = ($2 ~ /:public_config$/); next }
        /^ +\(Added by/ { next }
        is_public && NF { print $1 }'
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
# Skia's headers change struct layouts and inline code depending on these, so
# consumers must see the same values the library was built with.
target_compile_definitions(skia::skia INTERFACE @SKIA_PUBLIC_DEFINES@)

# SVG module (optional)
if(EXISTS "${SKIA_INSTALL_DIR}/lib/libsvg.a")
    add_library(skia::svg STATIC IMPORTED)
    set_target_properties(skia::svg PROPERTIES
        IMPORTED_LOCATION "${SKIA_INSTALL_DIR}/lib/libsvg.a"
    )
    target_link_libraries(skia::svg INTERFACE skia::skia)
    target_include_directories(skia::svg INTERFACE "${SKIA_INSTALL_DIR}")
endif()

# Text shaping (optional). Static archives are listed dependents first.
if(EXISTS "${SKIA_INSTALL_DIR}/lib/libskshaper.a")
    set(_skia_shaping_dependencies)
    foreach(_skia_library skunicode_icu skunicode_core harfbuzz icu)
        if(EXISTS "${SKIA_INSTALL_DIR}/lib/lib${_skia_library}.a")
            add_library(skia::${_skia_library} STATIC IMPORTED)
            set_target_properties(skia::${_skia_library} PROPERTIES
                IMPORTED_LOCATION
                    "${SKIA_INSTALL_DIR}/lib/lib${_skia_library}.a"
            )
            list(APPEND _skia_shaping_dependencies skia::${_skia_library})
        endif()
    endforeach()
    add_library(skia::skshaper STATIC IMPORTED)
    set_target_properties(skia::skshaper PROPERTIES
        IMPORTED_LOCATION "${SKIA_INSTALL_DIR}/lib/libskshaper.a"
    )
    target_link_libraries(skia::skshaper INTERFACE
        ${_skia_shaping_dependencies} skia::skia)
    target_include_directories(skia::skshaper INTERFACE "${SKIA_INSTALL_DIR}")
    target_compile_definitions(skia::skshaper INTERFACE
        @SKSHAPER_PUBLIC_DEFINES@)
endif()

# Platform-specific system dependencies
if(EMSCRIPTEN)
    target_link_options(skia::skia INTERFACE
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
    )
    return()
endif()

find_package(Threads REQUIRED)
target_link_libraries(skia::skia INTERFACE Threads::Threads ${CMAKE_DL_LIBS})

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(skia::skia INTERFACE
        GL
        EGL
        GLESv2
        fontconfig
        freetype
    )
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

    local defines
    defines=$(skia_public_defines | tr '\n' ' ' | sed 's/ $//')
    sed -i.bak "s|@SKIA_PUBLIC_DEFINES@|${defines}|" \
        "${SKIA_INSTALL}/lib/cmake/skia/skiaConfig.cmake"
    local shaper_defines
    shaper_defines=$(skshaper_public_defines | tr '\n' ' ' | sed 's/ $//')
    sed -i.bak "s|@SKSHAPER_PUBLIC_DEFINES@|${shaper_defines}|" \
        "${SKIA_INSTALL}/lib/cmake/skia/skiaConfig.cmake"
    rm -f "${SKIA_INSTALL}/lib/cmake/skia/skiaConfig.cmake.bak"
}

# --- Main ---
main() {
    echo "============================================"
    echo " Building Skia for circle project"
    echo " Version: ${SKIA_VERSION}"
    echo " Target: ${SKIA_TARGET}"
    echo " Build type: ${BUILD_TYPE}"
    echo "============================================"

    detect_platform
    setup_depot_tools
    if [ "${SKIA_INSTALL_ONLY}" != "1" ]; then
        setup_skia_source
        apply_circle_patches
        if [ "${PLATFORM}" = "wasm" ]; then
            setup_emsdk
        fi
        build_skia
    fi
    install_skia

    echo ""
    echo "============================================"
    echo " Done! Add to your CMake configure command:"
    echo "   -Dskia_DIR=${SKIA_INSTALL}/lib/cmake/skia"
    echo "============================================"
}

main "$@"
