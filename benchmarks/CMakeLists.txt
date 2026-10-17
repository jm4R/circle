add_executable(circle-performance performance.cpp)
target_link_libraries(circle-performance PRIVATE circle-test-core circle-backend-headers)
target_compile_definitions(circle-performance PRIVATE
    CIRCLE_BENCHMARK_COMPILER="${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}"
    CIRCLE_BENCHMARK_CONFIGURATION="$<CONFIG>"
)
