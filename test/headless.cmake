# Catch2 2.x flattens list-valued PROPERTIES arguments during discovery.
# Apply the environment after its generated test list has been included.
if (circle_headless_tests)
    set_tests_properties(${circle_headless_tests} PROPERTIES
        ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEO_DRIVER=dummy;SDL_VIDEODRIVER=dummy"
    )
endif()
