cmake_minimum_required(VERSION 3.21)

project(circle VERSION 0.1 LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake)

if (EMSCRIPTEN)
    list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/cmake/emscripten-adapters)
endif()

include(CMakeDependentOption)
include(cmake/CPM.cmake)

CPMAddPackage("gh:jm4R/reactive-cpp#develop")
CPMAddPackage(
    NAME SDL3
    GITHUB_REPOSITORY libsdl-org/SDL
    GIT_TAG release-3.2.24
)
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

cmake_dependent_option(CIRCLE_TEST "Generate test target" ON "${PROJECT_IS_TOP_LEVEL}" OFF)
option(CIRCLE_COVERAGE "Generate the coverage report" OFF)

if (CIRCLE_COVERAGE)
    include(cmake/CodeCoverage.cmake)
endif()

add_subdirectory(src)

if (CIRCLE_TEST)
    add_subdirectory(test)
endif()

add_subdirectory(examples/controls)
add_subdirectory(examples/demo)
add_subdirectory(examples/demo-declarative)
add_subdirectory(examples/experiments)