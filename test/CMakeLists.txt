CPMAddPackage("gh:catchorg/Catch2@2.13.8")
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/contrib")

include(Catch)

link_libraries(circle-backend-headers)

add_executable(circle-test
    anchors_test.cpp
    behavior_test.cpp
    border_image_test.cpp
    controls_test.cpp
    dialog_test.cpp
    double_spin_box_test.cpp
    combo_box_test.cpp
    flickable_test.cpp
    glow_test.cpp
    grid_test.cpp
    flow_test.cpp
    item_test.cpp
    layout_test.cpp
    linear_layout_test.cpp
    effects_test.cpp
    list_view_test.cpp
    menu_test.cpp
    password_field_test.cpp
    positioner_test.cpp
    popup_test.cpp
    rectangular_shadow_test.cpp
    scroll_area_test.cpp
    scroll_indicator_test.cpp
    shape_test.cpp
    spin_box_test.cpp
    stack_view_test.cpp
    structural_controls_test.cpp
    tab_bar_test.cpp
    theme_test.cpp
    value_controls_test.cpp
    text_field_test.cpp
    main_test.cpp
)

target_link_libraries(circle-test PRIVATE
    circle::core
    Catch2::Catch2
)

catch_discover_tests(circle-test)

add_executable(circle-progress-bar-window-test progress_bar_window_test.cpp)
target_link_libraries(circle-progress-bar-window-test PRIVATE circle::core)
add_test(NAME progress-bar-window COMMAND circle-progress-bar-window-test)
set_tests_properties(progress-bar-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-popup-window-test popup_window_test.cpp)
target_link_libraries(circle-popup-window-test PRIVATE circle::core)
add_test(NAME popup-window COMMAND circle-popup-window-test)
set_tests_properties(popup-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-drag-handler-window-test drag_handler_window_test.cpp)
target_link_libraries(circle-drag-handler-window-test PRIVATE circle::core)
add_test(NAME drag-handler-window COMMAND circle-drag-handler-window-test)
set_tests_properties(drag-handler-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-tap-handler-window-test tap_handler_window_test.cpp)
target_link_libraries(circle-tap-handler-window-test PRIVATE circle::core)
add_test(NAME tap-handler-window COMMAND circle-tap-handler-window-test)
set_tests_properties(tap-handler-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-pointer-handler-window-test pointer_handler_window_test.cpp)
target_link_libraries(circle-pointer-handler-window-test PRIVATE circle::core)
add_test(NAME pointer-handler-window COMMAND circle-pointer-handler-window-test)
set_tests_properties(pointer-handler-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-screen-window-test screen_window_test.cpp)
target_link_libraries(circle-screen-window-test PRIVATE circle::core)
add_test(NAME screen-window COMMAND circle-screen-window-test)
set_tests_properties(screen-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-shortcut-window-test shortcut_window_test.cpp)
target_link_libraries(circle-shortcut-window-test PRIVATE circle::core)
add_test(NAME shortcut-window COMMAND circle-shortcut-window-test)
set_tests_properties(shortcut-window PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-animation-memory-test animation_memory_test.cpp)
target_link_libraries(circle-animation-memory-test PRIVATE circle::core)
add_test(NAME animation-memory COMMAND circle-animation-memory-test)
set_tests_properties(animation-memory PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

add_executable(circle-control-animation-window-test
    control_animation_window_test.cpp)
target_link_libraries(circle-control-animation-window-test PRIVATE circle::core)
add_test(NAME control-animation-window COMMAND
    circle-control-animation-window-test)
set_tests_properties(control-animation-window PROPERTIES
    ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEODRIVER=dummy")

# Explicit integration target: requires a working OpenGL display, not a dummy driver.
add_executable(circle-gpu-test gpu_test.cpp main_test.cpp)
target_include_directories(circle-gpu-test PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(circle-gpu-test PRIVATE circle::core Catch2::Catch2)
option(CIRCLE_GPU_TEST "Register display-dependent GPU tests with CTest" OFF)
if (CIRCLE_GPU_TEST)
    add_test(NAME circle-gpu COMMAND circle-gpu-test)
    set_tests_properties(circle-gpu PROPERTIES LABELS gpu
        ENVIRONMENT "CIRCLE_RENDERER=opengl")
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
