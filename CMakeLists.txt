cmake_minimum_required(VERSION 3.21)

project(circle VERSION 0.1 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)

if (EMSCRIPTEN)
    list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake/emscripten-adapters)
endif()

include(CMakeDependentOption)
include(CMakePackageConfigHelpers)
include(GNUInstallDirs)
include(cmake/CPM.cmake)

CPMAddPackage("gh:jm4R/reactive-cpp#develop")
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

# SDL 3.2 reports SDL_STATIC_PIC but does not apply it to SDL3-static. Set the
# target property explicitly so the bundled archive can be linked into
# Circle's shared library on every toolchain that requires PIC.
foreach(circle_sdl_pic_target IN ITEMS SDL3-static SDL_uclibc)
    if (TARGET ${circle_sdl_pic_target})
        set_target_properties(${circle_sdl_pic_target} PROPERTIES
            POSITION_INDEPENDENT_CODE ON
        )
    endif()
endforeach()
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
target_link_libraries(circle-backend-headers INTERFACE
    SDL3::Headers
    skia::skia
)

cmake_dependent_option(CIRCLE_TEST "Generate test target" ON "${PROJECT_IS_TOP_LEVEL}" OFF)
cmake_dependent_option(
    CIRCLE_BUILD_EXAMPLES
    "Build Circle examples"
    ON
    "${PROJECT_IS_TOP_LEVEL}"
    OFF
)
option(CIRCLE_COVERAGE "Generate the coverage report" OFF)

if (CIRCLE_COVERAGE)
    include(cmake/CodeCoverage.cmake)
endif()

add_subdirectory(src)

if (CIRCLE_TEST)
    enable_testing()
    add_subdirectory(test)
endif()

if (CIRCLE_BUILD_EXAMPLES)
    add_subdirectory(examples/controls)
    add_subdirectory(examples/demo)
    add_subdirectory(examples/demo-declarative)
    add_subdirectory(examples/experiments)
endif()

set(circle_cmake_install_dir "${CMAKE_INSTALL_LIBDIR}/cmake/circle")

configure_package_config_file(
    cmake/circleConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/circleConfig.cmake"
    INSTALL_DESTINATION "${circle_cmake_install_dir}"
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

install(
    FILES "${SDL3_SOURCE_DIR}/LICENSE.txt"
    DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/circle"
    RENAME SDL3-LICENSE
)

if (EXISTS "${circle_SOURCE_DIR}/third_party/skia/source/LICENSE")
    install(
        FILES "${circle_SOURCE_DIR}/third_party/skia/source/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/circle"
        RENAME Skia-LICENSE
    )
endif()
