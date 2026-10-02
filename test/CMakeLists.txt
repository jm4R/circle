CPMAddPackage("gh:catchorg/Catch2@2.13.8")
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/contrib")

include(Catch)

link_libraries(circle-backend-headers)

add_executable(circle-test
    anchors_test.cpp
    animation_memory_test.cpp
    behavior_test.cpp
    border_image_test.cpp
    control_animation_window_test.cpp
    controls_test.cpp
    dialog_test.cpp
    double_spin_box_test.cpp
    combo_box_test.cpp
    embedded_view_test.cpp
    drag_handler_window_test.cpp
    flickable_test.cpp
    glow_test.cpp
    grid_test.cpp
    input_event_test.cpp
    flow_test.cpp
    item_test.cpp
    layout_test.cpp
    linear_layout_test.cpp
    effects_test.cpp
    list_view_test.cpp
    menu_test.cpp
    password_field_test.cpp
    pointer_handler_window_test.cpp
    popup_test.cpp
    popup_window_test.cpp
    progress_bar_window_test.cpp
    positioner_test.cpp
    rectangular_shadow_test.cpp
    screen_window_test.cpp
    scroll_area_test.cpp
    scene_test.cpp
    runtime_test.cpp
    scroll_indicator_test.cpp
    shape_test.cpp
    shortcut_window_test.cpp
    spin_box_test.cpp
    stack_view_test.cpp
    structural_controls_test.cpp
    tab_bar_test.cpp
    tap_handler_window_test.cpp
    theme_test.cpp
    value_controls_test.cpp
    text_field_test.cpp
    main_test.cpp
)

target_link_libraries(circle-test PRIVATE
    circle::core
    Catch2::Catch2
)

# Window-backed cases create a real (dummy-driven) SDL window; run the whole
# binary headless so it also works over SSH and in CI.
catch_discover_tests(circle-test
    PROPERTIES ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEODRIVER=dummy")

# Explicit integration target: requires a working OpenGL display, not a dummy driver.
add_executable(circle-gpu-test
    gpu_test.cpp
    external_opengl_test.cpp
    main_test.cpp
)
target_include_directories(circle-gpu-test PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(circle-gpu-test PRIVATE
    circle::core
    Catch2::Catch2
    SDL3::SDL3-static
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(circle-gpu-test PRIVATE GL EGL)
endif()
option(CIRCLE_GPU_TEST "Register display-dependent GPU tests with CTest" OFF)
if (CIRCLE_GPU_TEST)
    add_test(NAME circle-gpu COMMAND circle-gpu-test)
    # An empty driver overrides the headless SDL_VIDEODRIVER=dummy prefix.
    set_tests_properties(circle-gpu PROPERTIES LABELS gpu
        ENVIRONMENT "CIRCLE_RENDERER=opengl;SDL_VIDEODRIVER=")
endif()

if (REACTIVE_CPP_COVERAGE)
    add_gcovr_target_html(circle-coverage
        TEST_TARGET circle-test
        SOURCE_DIR ${PROJECT_SOURCE_DIR}/include
    )

    add_gcovr_target_xml(circle-coverage-xml
        TEST_TARGET circle-test
        SOURCE_DIR ${PROJECT_SOURCE_DIR}/include
    )
endif()
