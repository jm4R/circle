cmake_minimum_required(VERSION 3.21)

project(circle_standalone_app LANGUAGES CXX)

find_package(circle CONFIG REQUIRED)

add_executable(circle-standalone-app standalone_app.cpp)
target_link_libraries(circle-standalone-app PRIVATE circle::core)
