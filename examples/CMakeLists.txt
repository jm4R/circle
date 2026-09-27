if (EMSCRIPTEN)
    set(CMAKE_EXECUTABLE_SUFFIX ".html")
    set(circle_example_shell "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
    add_link_options("SHELL:--shell-file \"${circle_example_shell}\"")
endif()

add_subdirectory(controls)
add_subdirectory(demo)
add_subdirectory(demo-declarative)
add_subdirectory(experiments)
if (NOT EMSCRIPTEN)
    add_subdirectory(offscreen)
    add_subdirectory(external-sdl-host)
endif()

if (EMSCRIPTEN)
    foreach(example IN ITEMS
        circle-controls
        circle-demo
        circle-demo-declarative
        circle-experiments
    )
        set_property(TARGET ${example} APPEND PROPERTY
            LINK_DEPENDS "${circle_example_shell}")
    endforeach()
endif()
