cmake_minimum_required(VERSION 3.21)

project(circle_installed_package_test LANGUAGES CXX)

find_package(circle CONFIG REQUIRED)

add_executable(installed-app installed_app.cpp)
target_link_libraries(installed-app PRIVATE circle::core)
set_target_properties(installed-app PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<0:>")
