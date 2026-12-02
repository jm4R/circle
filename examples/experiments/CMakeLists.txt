add_executable(circle-experiments)
target_compile_features(circle-experiments PUBLIC cxx_std_17)

target_sources(circle-experiments PRIVATE
    experiments.cpp
)

target_link_libraries(circle-experiments
    PUBLIC circle::core
    PRIVATE circle-backend-headers
)
