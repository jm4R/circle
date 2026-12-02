add_executable(circle-text-editor text_editor.cpp)
target_compile_features(circle-text-editor PUBLIC cxx_std_17)
target_link_libraries(circle-text-editor PUBLIC circle::core)
