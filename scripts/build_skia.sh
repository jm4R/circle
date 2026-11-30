#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"

# --- Configuration ---
SKIA_VERSION="${SKIA_VERSION:-chrome/m148}"
# "native" selects the host. Desktop targets are intentionally native-only;
# Android and wasm can be cross-compiled from Linux/macOS.
SKIA_TARGET="${SKIA_TARGET:-native}"
SKIA_ANDROID_ABI="${SKIA_ANDROID_ABI:-arm64-v8a}"
SKIA_ANDROID_API="${SKIA_ANDROID_API:-26}"
SKIA_DIR="${PROJECT_DIR}/third_party/skia"
SKIA_SOURCE="${SKIA_DIR}/source"
# Skia's DEPS pin an emsdk checkout; bin/activate-emsdk installs the matching
# release into it. Circle's wasm toolchain reuses the same emsdk.
SKIA_EMSDK="${SKIA_SOURCE}/third_party/externals/emsdk"
case "${SKIA_TARGET}" in
    wasm)
        SKIA_BUILD_DIR="${SKIA_DIR}/out-wasm"
        SKIA_INSTALL="${SKIA_DIR}/install-wasm"
        ;;
    android)
        SKIA_BUILD_DIR="${SKIA_DIR}/out-android-${SKIA_ANDROID_ABI}"
        SKIA_INSTALL="${SKIA_DIR}/install-android-${SKIA_ANDROID_ABI}"
        ;;
    *)
        SKIA_BUILD_DIR="${SKIA_DIR}/out"
        SKIA_INSTALL="${SKIA_DIR}/install"
        ;;
esac
# Build types are installed side by side into one prefix, like vcpkg does:
# Release archives in lib/, Debug archives in debug/lib/.
BUILD_TYPE="${BUILD_TYPE:-Release}"
case "${BUILD_TYPE}" in
    Release)
        BUILD_TYPE_NAME="release"
        SKIA_LIBRARY_DIR="lib"
        ;;
    Debug)
        BUILD_TYPE_NAME="debug"
        SKIA_BUILD_DIR+="-debug"
        SKIA_LIBRARY_DIR="debug/lib"
        ;;
    *) echo "ERROR: BUILD_TYPE must be Release or Debug"; exit 1 ;;
esac
# SKIA_INSTALL_ONLY=1 re-runs only the install step from an existing build
# directory, without fetching sources or building.
SKIA_INSTALL_ONLY="${SKIA_INSTALL_ONLY:-0}"
NUM_JOBS="${NUM_JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}"
# Windows installs Python as python.exe; its python3.exe may be a Store stub.
if [ -z "${PYTHON:-}" ]; then
    if python3 -c '' 2>/dev/null; then
        PYTHON=python3
    else
        PYTHON=python
    fi
fi

# --- Platform detection ---
detect_platform() {
    local host
    case "$(uname -s)" in
        Linux*)  host="linux" ;;
        Darwin*) host="macos" ;;
        MINGW*|MSYS*|CYGWIN*) host="windows" ;;
        *) echo "ERROR: Unsupported host platform: $(uname -s)"; exit 1 ;;
    esac

    case "${SKIA_TARGET}" in
        native) PLATFORM="${host}" ;;
        linux|macos|windows)
            if [ "${SKIA_TARGET}" != "${host}" ]; then
                echo "ERROR: ${SKIA_TARGET} Skia builds require a ${SKIA_TARGET} host."
                exit 1
            fi
            PLATFORM="${SKIA_TARGET}"
            ;;
        android|wasm) PLATFORM="${SKIA_TARGET}" ;;
        *)
            echo "ERROR: SKIA_TARGET must be native, linux, windows, macos, android, or wasm"
            exit 1
            ;;
    esac
    echo "==> Host: ${host}; platform: ${PLATFORM}"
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
        if "${PYTHON}" tools/git-sync-deps; then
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
    "${PYTHON}" bin/activate-emsdk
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
    elif [ "${PLATFORM}" = "android" ]; then
        generate_android_gn_args "${args}"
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
            # Skia's MSVC toolchain sets no runtime library flag, so cl.exe
            # would default to the static CRT, which CMake consumers reject.
            if [ "${BUILD_TYPE}" = "Release" ]; then
                args+='extra_cflags=["/MD"] '
            else
                args+='extra_cflags=["/MDd"] '
            fi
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

generate_android_gn_args() {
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

    # Use the ninja binary pinned by Skia's DEPS rather than whatever is on PATH.
    "${PYTHON}" bin/fetch-ninja
    local ninja_binary="third_party/ninja/ninja"
    if [ "${PLATFORM}" = "windows" ]; then
        ninja_binary+=".exe"
    fi

    local targets=(skia modules/svg modules/skshaper)
    if [ "${PLATFORM}" = "windows" ]; then
        # Windows ICU loads its data from icudtl.dat at run time.
        targets+=(third_party/icu:icudata)
    fi

    echo "==> Building Skia (${NUM_JOBS} jobs)..."
    "${ninja_binary}" -C "${SKIA_BUILD_DIR}" -j "${NUM_JOBS}" "${targets[@]}"
}

# --- Install ---
skia_library_file() {
    if [ "${PLATFORM}" = "windows" ]; then
        echo "$1.lib"
    else
        echo "lib$1.a"
    fi
}

install_skia() {
    local library_dir="${SKIA_INSTALL}/${SKIA_LIBRARY_DIR}"
    echo "==> Installing Skia ${BUILD_TYPE} to ${library_dir}..."
    mkdir -p "${library_dir}" "${SKIA_INSTALL}/lib/cmake/skia"
    # Leave the other build type's archives in place.
    find "${library_dir}" -maxdepth 1 -type f -delete
    rm -rf "${SKIA_INSTALL}/include" "${SKIA_INSTALL}/modules" \
        "${SKIA_INSTALL}/src"

    cd "${SKIA_SOURCE}"

    cp "${SKIA_BUILD_DIR}/$(skia_library_file skia)" "${library_dir}/"

    if [ "${PLATFORM}" = "linux" ]; then
        local installed_skia="${library_dir}/libskia.a"
        nm -g --defined-only "${installed_skia}" | grep GrGLMakeGLXInterface >/dev/null
        nm -g --defined-only "${installed_skia}" | grep GrGLMakeEGLInterface >/dev/null
    fi

    # SVG plus text shaping: SkShaper and, where enabled, SkUnicode, HarfBuzz
    # and ICU. Some Skia revisions place the SVG archive under obj/.
    local optional_libraries=(
        svg
        skshaper
        skunicode_core
        skunicode_icu
        harfbuzz
        icu
    )
    for library in "${optional_libraries[@]}"; do
        local file
        file=$(skia_library_file "${library}")
        for candidate in "${SKIA_BUILD_DIR}/${file}" \
            "${SKIA_BUILD_DIR}/obj/modules/${library}/${file}"; do
            if [ -f "${candidate}" ]; then
                cp "${candidate}" "${library_dir}/"
                break
            fi
        done
    done
    if [ -f "${SKIA_BUILD_DIR}/icudtl.dat" ]; then
        cp "${SKIA_BUILD_DIR}/icudtl.dat" "${library_dir}/"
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
# skiaConfig.cmake is shared by every installed build type; each install also
# writes skia-<release|debug>.cmake with its archive directory and defines.
generate_cmake_config() {
    local config_dir="${SKIA_INSTALL}/lib/cmake/skia"
    local skia_defines
    skia_defines=$(skia_public_defines | tr '\n' ' ' | sed 's/ $//')
    local skshaper_defines
    skshaper_defines=$(skshaper_public_defines | tr '\n' ' ' | sed 's/ $//')
    cat > "${config_dir}/skia-${BUILD_TYPE_NAME}.cmake" << CMAKEOF
set(_skia_${BUILD_TYPE_NAME}_library_dir "${SKIA_LIBRARY_DIR}")
set(_skia_${BUILD_TYPE_NAME}_skia_defines ${skia_defines})
set(_skia_${BUILD_TYPE_NAME}_skshaper_defines ${skshaper_defines})
CMAKEOF

    cat > "${config_dir}/skiaConfig.cmake" << 'CMAKEOF'
if(TARGET skia::skia)
    return()
endif()

get_filename_component(SKIA_INSTALL_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

set(_skia_build_types)
foreach(_skia_build_type release debug)
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/skia-${_skia_build_type}.cmake")
        include("${CMAKE_CURRENT_LIST_DIR}/skia-${_skia_build_type}.cmake")
        list(APPEND _skia_build_types ${_skia_build_type})
    endif()
endforeach()
if(NOT _skia_build_types)
    set(skia_FOUND FALSE)
    set(skia_NOT_FOUND_MESSAGE
        "No Skia build type is installed in ${SKIA_INSTALL_DIR}")
    return()
endif()

# Debug consumers use Debug archives and other configurations Release ones.
# A missing build type falls back to the installed one; MSVC rejects that,
# because its debug and release runtime libraries cannot be mixed.
if("debug" IN_LIST _skia_build_types)
    set(_skia_for_debug debug)
else()
    set(_skia_for_debug release)
endif()
if("release" IN_LIST _skia_build_types)
    set(_skia_for_release release)
else()
    set(_skia_for_release debug)
endif()

function(_skia_library_path output build_type name)
    set(${output}
        "${SKIA_INSTALL_DIR}/${_skia_${build_type}_library_dir}/@LIBRARY_PREFIX@${name}@LIBRARY_SUFFIX@"
        PARENT_SCOPE)
endfunction()

function(_skia_import target name)
    add_library(${target} STATIC IMPORTED)
    foreach(_build_type IN LISTS _skia_build_types)
        string(TOUPPER ${_build_type} _configuration)
        _skia_library_path(_path ${_build_type} ${name})
        set_property(TARGET ${target} APPEND PROPERTY
            IMPORTED_CONFIGURATIONS ${_configuration})
        set_target_properties(${target} PROPERTIES
            IMPORTED_LOCATION_${_configuration} "${_path}")
    endforeach()
    string(TOUPPER ${_skia_for_debug} _debug)
    string(TOUPPER ${_skia_for_release} _release)
    set_target_properties(${target} PROPERTIES
        MAP_IMPORTED_CONFIG_DEBUG ${_debug}
        MAP_IMPORTED_CONFIG_RELEASE ${_release}
        MAP_IMPORTED_CONFIG_RELWITHDEBINFO ${_release}
        MAP_IMPORTED_CONFIG_MINSIZEREL ${_release}
    )
    target_include_directories(${target} INTERFACE "${SKIA_INSTALL_DIR}")
endfunction()

# Skia's headers change struct layouts and inline code depending on these, so
# consumers must see the values of the build type they link.
function(_skia_compile_definitions target name)
    foreach(_definition IN LISTS _skia_${_skia_for_debug}_${name}_defines)
        target_compile_definitions(${target} INTERFACE
            "$<$<CONFIG:Debug>:${_definition}>")
    endforeach()
    foreach(_definition IN LISTS _skia_${_skia_for_release}_${name}_defines)
        target_compile_definitions(${target} INTERFACE
            "$<$<NOT:$<CONFIG:Debug>>:${_definition}>")
    endforeach()
endfunction()

_skia_import(skia::skia skia)
_skia_compile_definitions(skia::skia skia)

# SVG module (optional)
_skia_library_path(_skia_svg_path ${_skia_for_release} svg)
if(EXISTS "${_skia_svg_path}")
    _skia_import(skia::svg svg)
    target_link_libraries(skia::svg INTERFACE skia::skia)
endif()

# Text shaping (optional). Static archives are listed dependents first.
_skia_library_path(_skia_skshaper_path ${_skia_for_release} skshaper)
if(EXISTS "${_skia_skshaper_path}")
    set(_skia_shaping_dependencies)
    foreach(_skia_library skunicode_icu skunicode_core harfbuzz icu)
        _skia_library_path(_skia_path ${_skia_for_release} ${_skia_library})
        if(EXISTS "${_skia_path}")
            _skia_import(skia::${_skia_library} ${_skia_library})
            list(APPEND _skia_shaping_dependencies skia::${_skia_library})
        endif()
    endforeach()
    _skia_import(skia::skshaper skshaper)
    target_link_libraries(skia::skshaper INTERFACE
        ${_skia_shaping_dependencies} skia::skia)
    _skia_compile_definitions(skia::skshaper skshaper)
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

if(ANDROID)
    target_link_libraries(skia::skia INTERFACE
        android
        EGL
        GLESv2
        log
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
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
        "-framework OpenGL"
        "-framework IOKit"
        "-framework IOSurface"
        "-framework ApplicationServices"
    )
elseif(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(skia::skia INTERFACE
        opengl32
        user32
        gdi32
        ole32
        oleaut32
        fontsub
        usp10
        advapi32
        d3d12
        dxgi
        d3dcompiler
    )
endif()
CMAKEOF

    local library_prefix="lib"
    local library_suffix=".a"
    if [ "${PLATFORM}" = "windows" ]; then
        library_prefix=""
        library_suffix=".lib"
    fi
    sed -i.bak \
        -e "s|@LIBRARY_PREFIX@|${library_prefix}|" \
        -e "s|@LIBRARY_SUFFIX@|${library_suffix}|" \
        "${config_dir}/skiaConfig.cmake"
    rm -f "${config_dir}/skiaConfig.cmake.bak"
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
