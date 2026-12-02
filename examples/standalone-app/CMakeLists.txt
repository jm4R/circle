cmake_minimum_required(VERSION 3.21)

project(circle_standalone_app LANGUAGES CXX)

find_package(circle CONFIG REQUIRED)

add_executable(circle-standalone-app standalone_app.cpp)
target_link_libraries(circle-standalone-app PRIVATE circle::core)

if (EMSCRIPTEN)
    set(circle_standalone_shell
        "${CMAKE_CURRENT_SOURCE_DIR}/../shell.html"
    )
    set_target_properties(circle-standalone-app PROPERTIES SUFFIX ".html")
    target_link_options(circle-standalone-app PRIVATE
        "SHELL:--shell-file \"${circle_standalone_shell}\""
    )
    set_property(TARGET circle-standalone-app APPEND PROPERTY
        LINK_DEPENDS "${circle_standalone_shell}"
    )
endif()
