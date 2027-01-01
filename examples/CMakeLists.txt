if (EMSCRIPTEN)
    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    set(circle_example_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    add_link_options("SHELL:--shell-file \"${circle_example_shell}\"")
endif()

add_subdirectory(controls)
add_subdirectory(demo)
add_subdirectory(demo-declarative)
add_subdirectory(experiments)
add_subdirectory(gallery)
add_subdirectory(markdown)
add_subdirectory(text-editor)
if (NOT EMSCRIPTEN)
    add_subdirectory(git-log)
    add_subdirectory(offscreen)
    add_subdirectory(external-sdl-host)

    if (CIRCLE_TEST)
        add_test(NAME circle-offscreen-smoke
            COMMAND circle-offscreen
                    "${CMAKE_CURRENT_BINARY_DIR}/offscreen-smoke.ppm")
        set_tests_properties(circle-offscreen-smoke PROPERTIES
            LABELS integration
            ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEO_DRIVER=dummy;SDL_VIDEODRIVER=dummy")

        if (CIRCLE_GPU_TEST)
            add_test(NAME circle-external-sdl-host-smoke
                COMMAND circle-external-sdl-host --smoke-test)
            set_tests_properties(circle-external-sdl-host-smoke PROPERTIES
                LABELS "gpu;integration"
                ENVIRONMENT "SDL_VIDEO_DRIVER=;SDL_VIDEODRIVER=")
        endif()
    endif()
endif()

if (EMSCRIPTEN)
    foreach(example IN ITEMS
        circle-controls
        circle-demo
        circle-demo-declarative
        circle-experiments
        circle-gallery
        circle-markdown
        circle-text-editor
    )
        set_property(TARGET ${example} APPEND PROPERTY
            LINK_DEPENDS "${circle_example_shell}")
    endforeach()
endif()
