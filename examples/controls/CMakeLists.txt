add_executable(circle-controls controls.cpp)
target_compile_features(circle-controls PUBLIC cxx_std_17)
target_link_libraries(circle-controls PUBLIC circle::core)
