if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.21)
    project(circle-external-sdl-host LANGUAGES CXX)
    find_package(circle CONFIG REQUIRED)
    find_package(SDL3 CONFIG REQUIRED)
endif()

add_executable(circle-external-sdl-host main.cpp)
target_compile_features(circle-external-sdl-host PRIVATE cxx_std_17)

if (TARGET SDL3::SDL3-static)
    set(circle_external_sdl_target SDL3::SDL3-static)
else()
    set(circle_external_sdl_target SDL3::SDL3)
endif()

target_link_libraries(circle-external-sdl-host PRIVATE
    circle::core
    ${circle_external_sdl_target}
)
