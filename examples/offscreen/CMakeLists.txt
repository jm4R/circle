add_executable(circle-offscreen)
target_compile_features(circle-offscreen PUBLIC cxx_std_17)

target_sources(circle-offscreen PRIVATE
    offscreen.cpp
)

target_link_libraries(circle-offscreen PUBLIC
    circle::core
)
