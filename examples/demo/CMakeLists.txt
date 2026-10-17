add_executable(circle-demo)
target_compile_features(circle-demo PUBLIC cxx_std_17)

target_sources(circle-demo PRIVATE
    demo.cpp
    api_showcase.cpp
)

target_link_libraries(circle-demo
    PUBLIC circle::core
    PRIVATE circle-backend-headers
)

if (EMSCRIPTEN)
    target_compile_definitions(circle-demo PRIVATE
        CIRCLE_DEMO_ASSET_DIR="/circle-demo-assets")
    target_link_options(circle-demo PRIVATE
        "SHELL:--preload-file \"${CMAKE_CURRENT_SOURCE_DIR}/assets@/circle-demo-assets\"")
    set_property(TARGET circle-demo APPEND PROPERTY LINK_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/ripple.sksl")
else()
    configure_file(assets/ripple.sksl assets/ripple.sksl COPYONLY)
    target_compile_definitions(circle-demo PRIVATE
        CIRCLE_DEMO_ASSET_DIR="${CMAKE_CURRENT_BINARY_DIR}/assets")
    if (CIRCLE_TEST)
        add_test(NAME circle-demo-smoke COMMAND circle-demo --smoke-test)
        set_tests_properties(circle-demo-smoke PROPERTIES LABELS integration
            ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEO_DRIVER=dummy;SDL_VIDEODRIVER=dummy")
    endif()
endif()
