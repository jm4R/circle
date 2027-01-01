CPMAddPackage("gh:catchorg/Catch2@2.13.8")
list(APPEND CMAKE_MODULE_PATH "${Catch2_SOURCE_DIR}/contrib")

include(Catch)

link_libraries(circle-backend-headers)

add_executable(circle-test
    accessibility_test.cpp
    adjusted_theme_test.cpp
    anchors_test.cpp
    apple_keys_test.cpp
    baseline_test.cpp
    animation_memory_test.cpp
    animation_group_test.cpp
    property_action_test.cpp
    typed_behavior_test.cpp
    behavior_test.cpp
    border_image_test.cpp
    control_animation_window_test.cpp
    controls_test.cpp
    declarative_test.cpp
    dial_test.cpp
    dialog_test.cpp
    double_spin_box_test.cpp
    enabled_test.cpp
    drag_test.cpp
    button_group_test.cpp
    canvas_test.cpp
    children_bounds_test.cpp
    combo_box_test.cpp
    container_test.cpp
    child_container_test.cpp
    pane_hierarchy_test.cpp
    embedded_view_test.cpp
    drag_handler_window_test.cpp
    drag_translation_test.cpp
    drag_spaces_test.cpp
    drag_direction_test.cpp
    file_dialog_test.cpp
    flickable_test.cpp
    glow_test.cpp
    radial_gradient_test.cpp
    rectangle_test.cpp
    grid_test.cpp
    grid_view_test.cpp
    icon_test.cpp
    tool_bar_test.cpp
    menu_bar_test.cpp
    tool_button_test.cpp
    image_loading_test.cpp
    grid_layout_test.cpp
    stack_layout_test.cpp
    grid_stretch_test.cpp
    sparse_grid_test.cpp
    input_event_test.cpp
    mouse_area_buttons_test.cpp
    sdl_buttons_test.cpp
    hover_routing_test.cpp
    grab_hover_test.cpp
    reentrant_input_test.cpp
    negative_z_input_test.cpp
    easing_test.cpp
    diagnostics_test.cpp
    flow_test.cpp
    focus_test.cpp
    font_lifetime_test.cpp
    item_test.cpp
    layout_test.cpp
    lifetime_stress_test.cpp
    linear_layout_test.cpp
    uniform_layout_test.cpp
    stretch_layout_test.cpp
    editable_combo_box_test.cpp
    effects_test.cpp
    list_view_test.cpp
    list_view_header_test.cpp
    list_view_section_test.cpp
    list_view_sizes_test.cpp
    model_move_test.cpp
    loader_test.cpp
    malformed_text_test.cpp
    loader_callback_lifetime_test.cpp
    component_lifetime_test.cpp
    ptr_lifetime_test.cpp
    markdown_document_test.cpp
    markdown_view_test.cpp
    menu_test.cpp
    pane_test.cpp
    password_field_test.cpp
    pointer_handler_window_test.cpp
    handler_item_takeover_test.cpp
    handler_filters_test.cpp
    drag_callback_lifetime_test.cpp
    drag_property_lifetime_test.cpp
    tap_callback_lifetime_test.cpp
    popup_placement_test.cpp
    popup_test.cpp
    drawer_test.cpp
    popup_window_test.cpp
    progress_bar_window_test.cpp
    positioner_test.cpp
    positioner_edges_test.cpp
    repeater_reentrant_test.cpp
    row_extents_test.cpp
    repeater_live_roles_test.cpp
    repeater_notification_test.cpp
    rectangular_shadow_test.cpp
    screen_window_test.cpp
    scroll_area_test.cpp
    scene_test.cpp
    runtime_test.cpp
    readonly_property_test.cpp
    scroll_indicator_test.cpp
    shape_test.cpp
    shader_effect_test.cpp
    shortcut_window_test.cpp
    shortcut_parent_test.cpp
    window_close_test.cpp
    spin_box_test.cpp
    stack_view_test.cpp
    structural_controls_test.cpp
    switch_drag_test.cpp
    tab_bar_test.cpp
    table_editing_test.cpp
    table_selection_test.cpp
    table_view_test.cpp
    tap_handler_window_test.cpp
    theme_test.cpp
    value_controls_test.cpp
    text_area_test.cpp
    text_edit_test.cpp
    text_field_test.cpp
    text_input_test.cpp
    text_layout_test.cpp
    text_conformance_test.cpp
    text_elide_test.cpp
    text_shaping_test.cpp
    tree_view_test.cpp
    validator_test.cpp
    version_test.cpp
    visible_test.cpp
    main_test.cpp
)

target_link_libraries(circle-test PRIVATE
    circle-test-core
    Catch2::Catch2
)

# Window-backed cases create a real (dummy-driven) SDL window; run the whole
# binary headless so it also works over SSH and in CI.
catch_discover_tests(circle-test TEST_LIST circle_headless_tests)
set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/headless.cmake"
)

# Explicit integration target: requires a working OpenGL display, not a dummy driver.
add_executable(circle-gpu-test
    gpu_test.cpp
    external_opengl_test.cpp
    main_test.cpp
)
target_include_directories(circle-gpu-test PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(circle-gpu-test PRIVATE
    circle-test-core
    Catch2::Catch2
    SDL3::SDL3-static
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(circle-gpu-test PRIVATE GL EGL)
endif()

# Real dynamic-plugin deployment test. The host includes only its own contract;
# Circle is linked exclusively by the two loadable modules.
add_library(circle-multi-plugin-a MODULE multi_plugin.cpp)
add_library(circle-multi-plugin-b MODULE multi_plugin.cpp)
foreach(plugin_target IN ITEMS circle-multi-plugin-a circle-multi-plugin-b)
    target_link_libraries(${plugin_target} PRIVATE circle::core ${CMAKE_DL_LIBS})
    set_target_properties(${plugin_target} PROPERTIES PREFIX "")
endforeach()
target_compile_definitions(circle-multi-plugin-a PRIVATE
    CIRCLE_PLUGIN_ANIMATION_TARGET=10)
target_compile_definitions(circle-multi-plugin-b PRIVATE
    CIRCLE_PLUGIN_ANIMATION_TARGET=20)

add_executable(circle-multi-plugin-host multi_plugin_host.cpp)
target_link_libraries(circle-multi-plugin-host PRIVATE SDL3::SDL3-static)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(circle-multi-plugin-host PRIVATE GL ${CMAKE_DL_LIBS})
endif()

# A program and plugins with one scene. One plugin is built like Debug and the
# other like Release, whatever the program is.
add_library(circle-shared-scene-debug MODULE shared_scene_plugin.cpp)
add_library(circle-shared-scene-release MODULE shared_scene_plugin.cpp)
foreach(plugin_target IN ITEMS
        circle-shared-scene-debug circle-shared-scene-release)
    target_link_libraries(${plugin_target} PRIVATE circle::core)
    set_target_properties(${plugin_target} PROPERTIES PREFIX "")
    # Unique symbols keep a library loaded, and the test reloads it.
    target_compile_options(${plugin_target} PRIVATE
        $<$<CXX_COMPILER_ID:GNU>:-fno-gnu-unique>)
endforeach()
if (MSVC)
    target_compile_options(circle-shared-scene-debug PRIVATE /UNDEBUG /Od)
    target_compile_options(circle-shared-scene-release PRIVATE /DNDEBUG)
else()
    target_compile_options(circle-shared-scene-debug PRIVATE -UNDEBUG -O0)
    target_compile_options(circle-shared-scene-release PRIVATE -DNDEBUG -O2)
endif()
add_executable(circle-shared-scene-host shared_scene_host.cpp)
target_link_libraries(circle-shared-scene-host PRIVATE
    circle::core ${CMAKE_DL_LIBS})
add_test(NAME circle-shared-scene COMMAND circle-shared-scene-host
    $<TARGET_FILE:circle-shared-scene-debug>
    $<TARGET_FILE:circle-shared-scene-release>)
set_tests_properties(circle-shared-scene PROPERTIES
    ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEO_DRIVER=dummy;SDL_VIDEODRIVER=dummy")

set(circle_noticed_components
    reactive-cpp "Roboto fonts" SDL "HIDAPI (part of SDL)"
    "yuv2rgb (part of SDL)" Skia)
foreach(component IN ITEMS
        expat freetype harfbuzz libjpeg-turbo libpng libwebp wuffs zlib)
    list(APPEND circle_noticed_components "${component} (part of Skia)")
endforeach()
if (TARGET skia::icu)
    list(APPEND circle_noticed_components "icu (part of Skia)")
endif()
list(JOIN circle_noticed_components "," circle_noticed_components)
add_test(NAME circle-third-party-notices COMMAND "${CMAKE_COMMAND}"
    "-DNOTICES=${circle_BINARY_DIR}/THIRD-PARTY-NOTICES.txt"
    "-DCOMPONENTS=${circle_noticed_components}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/third_party_notices.cmake")

add_test(NAME circle-installed-package COMMAND "${CMAKE_COMMAND}"
    "-DCIRCLE_BUILD_DIR=${circle_BINARY_DIR}"
    "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/installed-package"
    "-DSTANDALONE_APP=${circle_SOURCE_DIR}/examples/standalone-app"
    "-DCONFIG=$<CONFIG>"
    "-DGENERATOR=${CMAKE_GENERATOR}"
    "-DCXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DCXX_FLAGS=${CMAKE_CXX_FLAGS}"
    "-DEXE_LINKER_FLAGS=${CMAKE_EXE_LINKER_FLAGS}"
    "-DOSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}"
    "-DOSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}"
    "-DMSVC_RUNTIME_LIBRARY=${CMAKE_MSVC_RUNTIME_LIBRARY}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/installed-package/run.cmake")
set_tests_properties(circle-installed-package PROPERTIES TIMEOUT 600
    ENVIRONMENT "CIRCLE_RENDERER=raster;SDL_VIDEO_DRIVER=dummy;SDL_VIDEODRIVER=dummy")

option(CIRCLE_GPU_TEST "Register display-dependent GPU tests with CTest" OFF)
if (CIRCLE_GPU_TEST)
    add_test(NAME circle-gpu COMMAND circle-gpu-test)
    add_test(NAME circle-multi-plugin COMMAND circle-multi-plugin-host
        $<TARGET_FILE:circle-multi-plugin-a>
        $<TARGET_FILE:circle-multi-plugin-b>)
    # Empty drivers override both SDL3 and legacy SDL2 headless prefixes.
    set_tests_properties(circle-gpu circle-multi-plugin PROPERTIES LABELS gpu
        ENVIRONMENT "CIRCLE_RENDERER=opengl;SDL_VIDEO_DRIVER=;SDL_VIDEODRIVER=")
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
