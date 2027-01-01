PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# A commit of the branch chrome/m160, so that every machine builds the same Skia.
SKIA_VERSION="${SKIA_VERSION:-282402b2e07fb97cda40d1c97e11e262348fb8ea}"
SKIA_DIR="${PROJECT_DIR}/third_party/skia"
SKIA_SOURCE="${SKIA_DIR}/source"
SKIA_BUILD_SUFFIX=""
SKIA_PATCH=""
SKIA_LIBRARY_PREFIX="lib"
SKIA_LIBRARY_SUFFIX=".a"
SKIA_NINJA="third_party/ninja/ninja"
SKIA_TARGETS=(skia modules/svg modules/skshaper)

host_platform() {
    local system
    system=$(uname -s)
    case "${system}" in
        Linux*) echo linux ;;
        Darwin*) echo macos ;;
        MINGW*|MSYS*|CYGWIN*) echo windows ;;
        *) echo "ERROR: Unsupported host platform: ${system}" >&2; return 1 ;;
    esac
}

configure_build() {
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
}

prepare_platform() { :; }
verify_skia_archive() { :; }
skia_gn() { bin/gn "$@"; }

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

apply_circle_patch() {
    [ -n "${SKIA_PATCH}" ] || return 0

    local patch_file="${PROJECT_DIR}/scripts/patches/${SKIA_PATCH}"
    cd "${SKIA_SOURCE}"
    if git apply --reverse --check "${patch_file}" 2>/dev/null; then
        echo "==> ${SKIA_PATCH} already applied"
    elif git apply --check "${patch_file}"; then
        echo "==> Applying ${SKIA_PATCH}"
        git apply "${patch_file}"
    else
        echo "ERROR: ${SKIA_PATCH} does not apply to ${SKIA_VERSION}"
        echo "       Update scripts/patches/${SKIA_PATCH} for this Skia revision."
        exit 1
    fi
}

desktop_gn_args() {
    local args="$1"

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

    echo "${args}"
}

generate_gn_args() {
    local args=""

    # Build type
    if [ "${BUILD_TYPE}" = "Release" ]; then
        args+='is_official_build=true is_debug=false '
    else
        args+='is_official_build=false is_debug=true '
    fi

    # Chromium's allocator, by default in builds with Clang. Its use in public
    # headers would bring its own headers to everything that uses Skia.
    args+='skia_use_partition_alloc=false '
    platform_gn_args "${args}"
}

# --- Build ---
build_skia() {
    cd "${SKIA_SOURCE}"
    local gn_args
    gn_args=$(generate_gn_args)

    echo "==> Configuring Skia..."
    echo "    GN args: ${gn_args}"

    skia_gn gen "${SKIA_BUILD_DIR}" --args="${gn_args}"

    # Use the ninja binary pinned by Skia's DEPS rather than whatever is on PATH.
    "${PYTHON}" bin/fetch-ninja
    echo "==> Building Skia (${NUM_JOBS} jobs)..."
    "${SKIA_NINJA}" -C "${SKIA_BUILD_DIR}" -j "${NUM_JOBS}" "${SKIA_TARGETS[@]}"
}

# --- Install ---
skia_library_file() {
    echo "${SKIA_LIBRARY_PREFIX}$1${SKIA_LIBRARY_SUFFIX}"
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

    verify_skia_archive "${library_dir}/$(skia_library_file skia)"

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

    # 3. Private source headers that installed headers include, and theirs
    local missing_header=1
    while [ "${missing_header}" = 1 ]; do
        missing_header=0
        while read -r header; do
            if [ -f "${header}" ] && [ ! -f "${SKIA_INSTALL}/${header}" ]; then
                mkdir -p "${SKIA_INSTALL}/${header%/*}"
                cp "${header}" "${SKIA_INSTALL}/${header}"
                missing_header=1
            fi
        done < <(find "${SKIA_INSTALL}" -name '*.h' -exec \
            sed -n 's|^#[[:space:]]*include "\(src/[^"]*\)".*|\1|p' {} + | sort -u)
    done

    install_licenses

    # Generate CMake config
    generate_cmake_config

    echo "==> Skia installed successfully!"
    echo "    Install dir: ${SKIA_INSTALL}"
    echo "    Use -Dskia_DIR=${SKIA_INSTALL}/lib/cmake/skia in CMake"
}

# --- Licenses ---
# Third-party directories compiled into the installed archives, as GN reports
# them for this platform.
skia_third_party() {
    cd "${SKIA_SOURCE}"
    local dependencies="" target label
    for target in "${SKIA_TARGETS[@]}"; do
        case "${target}" in
            */*) label="//${target}" ;;
            *) label="//:${target}" ;;
        esac
        dependencies+=$(skia_gn desc "${SKIA_BUILD_DIR}" "${label}" deps --all)
        dependencies+=$'\n'"${label}"$'\n'
    done
    # //third_party:fontconfig is the system library, linked dynamically.
    echo "${dependencies}" | tr -d '\r' |
        sed -n 's|^ *//third_party/\([^:]*\).*|\1|p' | sort -u
}

copy_license() {
    local name="$1"
    shift
    local directory="${SKIA_INSTALL}/share/licenses/${name}"
    mkdir -p "${directory}"
    cp "$@" "${directory}/"
}

# Circle copies these into its own package, because its library contains the
# code. A dependency without an entry here fails the build on purpose.
install_licenses() {
    rm -rf "${SKIA_INSTALL}/share/licenses"
    local third_party
    third_party=$(skia_third_party)
    if [ -z "${third_party}" ]; then
        echo "ERROR: Cannot list Skia's third-party dependencies" >&2
        exit 1
    fi

    cd "${SKIA_SOURCE}"
    copy_license skia LICENSE
    local externals="third_party/externals" name
    for name in ${third_party}; do
        case "${name}" in
            brotli | icu | libpng | wuffs | zlib)
                copy_license "${name}" "${externals}/${name}/LICENSE"
                ;;
            expat | harfbuzz)
                copy_license "${name}" "${externals}/${name}/COPYING"
                ;;
            cpu-features)
                local cpu_features="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}/sources/android/cpufeatures"
                copy_license "${name}" "${cpu_features}/NOTICE"
                # The compiled file has a license of its own.
                sed -n '1,/\*\//p' "${cpu_features}/cpu-features.c" \
                    > "${SKIA_INSTALL}/share/licenses/${name}/LICENSE"
                ;;
            freetype2)
                copy_license freetype "${externals}/freetype/LICENSE.TXT" \
                    "${externals}/freetype/docs/FTL.TXT"
                local year
                year=$(sed -n 's/.*Copyright (C) 1996-\([0-9]*\) by.*/\1/p' \
                    "${externals}/freetype/include/freetype/freetype.h")
                echo "Portions of this software are copyright © ${year} The FreeType Project (www.freetype.org). All rights reserved." \
                    > "${SKIA_INSTALL}/share/licenses/freetype/CREDIT"
                # Its autofitter contains HarfBuzz code.
                copy_license harfbuzz "${externals}/harfbuzz/COPYING"
                ;;
            libjpeg-turbo)
                copy_license "${name}" "${externals}/${name}/LICENSE.md" \
                    "${externals}/${name}/README.ijg"
                echo "This software is based in part on the work of the Independent JPEG Group." \
                    > "${SKIA_INSTALL}/share/licenses/${name}/CREDIT"
                ;;
            libwebp)
                copy_license "${name}" "${externals}/${name}/COPYING" \
                    "${externals}/${name}/PATENTS"
                ;;
            *)
                echo "ERROR: Add the license of Skia's third_party/${name} to install_licenses()" >&2
                exit 1
                ;;
        esac
    done
}

# Defines from Skia's *_public GN configs, plus SK_RELEASE/SK_DEBUG, which
# otherwise follow the consumer's NDEBUG instead of Skia's build type.
skia_public_defines() {
    cd "${SKIA_SOURCE}"
    skia_gn desc "${SKIA_BUILD_DIR}" //:skia defines --blame | awk '
        /^From / { is_public = ($2 ~ /_public$/); next }
        /^ +\(Added by/ { next }
        is_public && NF { print $1 }' || return 1
    if [ "${BUILD_TYPE}" = "Release" ]; then
        echo SK_RELEASE
    else
        echo SK_DEBUG
    fi
}

# Public defines of SkShaper and the SkUnicode implementation it links.
skshaper_public_defines() {
    cd "${SKIA_SOURCE}"
    skia_gn desc "${SKIA_BUILD_DIR}" //modules/skshaper:skshaper defines \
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
    )
endif()
CMAKEOF

    sed -i.bak \
        -e "s|@LIBRARY_PREFIX@|${SKIA_LIBRARY_PREFIX}|" \
        -e "s|@LIBRARY_SUFFIX@|${SKIA_LIBRARY_SUFFIX}|" \
        "${config_dir}/skiaConfig.cmake"
    rm -f "${config_dir}/skiaConfig.cmake.bak"
}

main() {
    local platform="$1"
    local host
    host=$(host_platform)
    case "${platform}" in
        linux|macos|windows)
            if [ "${platform}" != "${host}" ]; then
                echo "ERROR: ${platform} Skia builds require a ${platform} host."
                return 1
            fi
            ;;
    esac
    SKIA_BUILD_DIR="${SKIA_DIR}/out${SKIA_BUILD_SUFFIX}"
    SKIA_INSTALL="${SKIA_DIR}/install${SKIA_BUILD_SUFFIX}"
    configure_build

    echo "============================================"
    echo " Building Skia for circle project"
    echo " Version: ${SKIA_VERSION}"
    echo " Target: ${platform}"
    echo " Build type: ${BUILD_TYPE}"
    echo "============================================"

    echo "==> Host: ${host}; platform: ${platform}"
    if [ "${SKIA_INSTALL_ONLY}" != "1" ]; then
        setup_skia_source
        apply_circle_patch
        prepare_platform
        build_skia
    fi
    install_skia

    echo ""
    echo "============================================"
    echo " Done! Add to your CMake configure command:"
    echo "   -Dskia_DIR=${SKIA_INSTALL}/lib/cmake/skia"
    echo "============================================"
}
