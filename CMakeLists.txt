cmake_minimum_required(VERSION 3.21)

project(circle VERSION 0.1 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)

include(CMakeDependentOption)
include(CMakePackageConfigHelpers)
include(GNUInstallDirs)
include(cmake/CPM.cmake)

CPMAddPackage("gh:jm4R/reactive-cpp#c65ee7339f763736fc086439f6667e1965a0ecbe")
if (EMSCRIPTEN)
    # Emscripten provides SDL3 as a system port. Its package supplies imported
    # targets that add -sUSE_SDL=3 to compilation and final application links.
    find_package(SDL3 CONFIG REQUIRED)
else()
    CPMAddPackage(
        NAME SDL3
        GITHUB_REPOSITORY libsdl-org/SDL
        GIT_TAG release-3.2.24
        OPTIONS
            "SDL_SHARED OFF"
            "SDL_STATIC ON"
            "SDL_STATIC_PIC ON"
            "SDL_INSTALL OFF"
    )

    # SDL 3.2 reports SDL_STATIC_PIC but does not apply it to SDL3-static. Set
    # the property explicitly so the archive can be linked into Circle's
    # shared library on every toolchain that requires PIC.
    foreach(circle_sdl_pic_target IN ITEMS SDL3-static SDL_uclibc)
        if (TARGET ${circle_sdl_pic_target})
            set_target_properties(${circle_sdl_pic_target} PROPERTIES
                POSITION_INDEPENDENT_CODE ON
            )
        endif()
    endforeach()
endif()
# CPMAddPackage(
#     NAME SDL3_ttf
#     GITHUB_REPOSITORY libsdl-org/SDL_ttf
#     GIT_TAG release-3.2.2
# )
# CPMAddPackage(
#     NAME SDL3_image
#     GITHUB_REPOSITORY libsdl-org/SDL_image
#     GIT_TAG release-3.2.4
# )
find_package(skia CONFIG)
if (NOT skia_FOUND)
    message(FATAL_ERROR
        "Could not find Skia. Please build it first by running:\n"
        "  ./scripts/build_skia.sh\n"
        "(SKIA_TARGET=wasm ./scripts/build_skia.sh for Emscripten builds)\n"
        "\n"
        "Or set skia_DIR manually:\n"
        "  cmake -Dskia_DIR=<path-to-skia>/lib/cmake/skia ...\n"
    )
endif()

# Backend-aware tests and experiments may use native SDL/Skia headers. This
# build-tree-only target is deliberately not linked by or exported with
# circle::core.
add_library(circle-backend-headers INTERFACE)
target_include_directories(circle-backend-headers INTERFACE
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
)
# Skia's release archive has no RTTI. UBSan vptr checks on its polymorphic
# classes would introduce undefined Skia typeinfo references at final link.
target_compile_options(circle-backend-headers INTERFACE
    $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-fno-sanitize=vptr>
)
target_link_libraries(circle-backend-headers INTERFACE
    SDL3::Headers
    skia::skia
)

# The test suite needs an SDL video driver, which Emscripten only provides
# inside a browser page.
cmake_dependent_option(CIRCLE_TEST "Generate test target" ON
    "${PROJECT_IS_TOP_LEVEL};NOT EMSCRIPTEN;NOT ANDROID" OFF)
cmake_dependent_option(
    CIRCLE_BUILD_EXAMPLES
    "Build Circle examples"
    ON
    "${PROJECT_IS_TOP_LEVEL}"
    OFF
)
cmake_dependent_option(CIRCLE_WASM_SMOKE_TEST
    "Generate the browser smoke test (run with emrun)" ON
    "${PROJECT_IS_TOP_LEVEL};EMSCRIPTEN" OFF)
cmake_dependent_option(CIRCLE_BENCHMARKS "Build headless performance baselines" OFF
    "NOT EMSCRIPTEN" OFF)
option(CIRCLE_COVERAGE "Generate the coverage report" OFF)

if (CIRCLE_COVERAGE)
    include(cmake/CodeCoverage.cmake)
endif()

set(circle_cmake_install_dir "${CMAKE_INSTALL_LIBDIR}/cmake/circle")
set(circle_wasm_skia_install_dir
    "${CMAKE_INSTALL_LIBDIR}/circle/wasm"
)

# Windows has no rpath: executables load circle-core.dll and Skia's ICU data
# only from their own directory.
if (WIN32 AND PROJECT_IS_TOP_LEVEL AND NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
endif()

add_subdirectory(src)

if (CIRCLE_TEST)
    enable_testing()
    add_subdirectory(test/public-api)
    add_subdirectory(test)
endif()

if (CIRCLE_WASM_SMOKE_TEST)
    enable_testing()
    add_subdirectory(test/wasm)
endif()

if (CIRCLE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if (CIRCLE_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()

configure_package_config_file(
    cmake/circleConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/circleConfig.cmake"
    INSTALL_DESTINATION "${circle_cmake_install_dir}"
    PATH_VARS circle_wasm_skia_install_dir
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/circleConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMinorVersion
)

install(
    EXPORT circleTargets
    FILE circleTargets.cmake
    NAMESPACE circle::
    DESTINATION "${circle_cmake_install_dir}"
)

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/circleConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/circleConfigVersion.cmake"
    DESTINATION "${circle_cmake_install_dir}"
)

install(
    FILES LICENSE.txt
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/circle"
)

if (NOT EMSCRIPTEN)
    install(
        FILES "${SDL3_SOURCE_DIR}/LICENSE.txt"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/circle"
        RENAME SDL3-LICENSE
    )
endif()

if (EXISTS "${circle_SOURCE_DIR}/third_party/skia/source/LICENSE")
    install(
        FILES "${circle_SOURCE_DIR}/third_party/skia/source/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/circle"
        RENAME Skia-LICENSE
    )
endif()
