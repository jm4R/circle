set(circle_include_dir ${circle_SOURCE_DIR}/include/circle)

# WebAssembly does not have a native shared-library deployment model matching
# DLLs, dylibs and ELF DSOs. Keep the regular Emscripten build static until
# Circle gains a deliberate SIDE_MODULE/MAIN_MODULE packaging mode.
if (EMSCRIPTEN)
    set(circle_library_type STATIC)
else()
    set(circle_library_type SHARED)
endif()

add_library(circle-core-objects OBJECT
    anchors.cpp
    private/apple_keys.hpp private/apple_keys.cpp
    animation_driver.cpp
    animation_group.cpp
    behavior.cpp
    border_image.cpp
    controls/abstract_button.cpp
    controls/button.cpp
    opengl.cpp
    controls/check_box.cpp
    controls/control.cpp
    controls/dial.cpp
    controls/dialog.cpp
    controls/dialog_button_box.cpp
    controls/double_spin_box.cpp
    drag.cpp
    drag_handler.cpp
    drop_area.cpp
    embedded_view.cpp
    private/current_opengl.cpp
    private/current_opengl.hpp
    application.cpp
    color.cpp
    column.cpp
    controls/combo_box.cpp
    number_animation.cpp
    pause_animation.cpp
    transition.cpp
    event.cpp
    experimental/markdown_view.cpp
    font.cpp
    gradient.cpp
    grid.cpp
    grid_layout.cpp
    stack_layout.cpp
    flow.cpp
    focus_scope.cpp
    private/mnemonic.hpp private/mnemonic.cpp
    diagnostics.cpp
    accessibility.cpp
    glow.cpp
    drop_shadow.cpp
    controls/busy_indicator.cpp
    controls/frame.cpp
    controls/group_box.cpp
    controls/pane.cpp
    icon.cpp
    image.cpp
    image_cache.cpp
    private/icon_image.hpp private/icon_image.cpp
    private/image_decode.hpp
    inner_shadow.cpp
    item.cpp
    layout.cpp
    linear_layout.cpp
    row_layout.cpp
    column_layout.cpp
    item_layer.cpp
    shader_effect_source.cpp
    shader_effect.cpp
    shortcut.cpp
    controls/switch_control.cpp
    controls/tab_bar.cpp
    controls/tab_button.cpp
    controls/tool_bar.cpp
    controls/tool_button.cpp
    controls/tool_separator.cpp
    multi_effect.cpp
    opacity_mask.cpp
    private/effect_source_proxy.cpp
    private/control_paint.cpp
    private/markdown_document.hpp private/markdown_document.cpp
    private/markdown_layout.hpp private/markdown_layout.cpp
    private/row_extents.cpp
    private/display_text.hpp
    private/text_layout.cpp
    private/text_shaping.cpp
    private/background_tasks.hpp
    private/background_tasks.cpp
    private/text_shaping.hpp
    private/font_fallback.hpp
    controls/private/spin_box_control.cpp
    controls/private/text_control.cpp
    private/source_layer.cpp
    private/render_device.cpp
    private/texture_backend.hpp
    private/key_names.hpp
    texture.cpp
    grid_view.cpp
    item_view.cpp
    list_view.cpp
    table_view.cpp
    tree_view.cpp
    loader.cpp
    mouse_area.cpp
    controls/menu.cpp
    controls/menu_bar.cpp
    controls/menu_bar_item.cpp
    controls/menu_item.cpp
    controls/menu_separator.cpp
    controls/button_group.cpp
    controls/container.cpp
    object.cpp
    controls/password_field.cpp
    positioner.cpp
    controls/progress_bar.cpp
    controls/popup.cpp
    controls/drawer.cpp
    pointer_handler.cpp
    tap_handler.cpp
    radial_gradient.cpp
    conical_gradient.cpp
    rectangular_glow.cpp
    rectangular_shadow.cpp
    rectangle.cpp
    canvas.cpp
    file_dialog.cpp
    shape.cpp
    shape_path.cpp
    controls/slider.cpp
    controls/spin_box.cpp
    controls/stack_view.cpp
    row.cpp
    controls/radio_button.cpp
    flickable.cpp
    controls/scroll_bar.cpp
    controls/scroll_indicator.cpp
    screen.cpp
    controls/scroll_area.cpp
    controls/separator.cpp
    text.cpp
    controls/header_view.cpp
    controls/label.cpp
    text_editor.cpp
    text_edit.cpp
    text_input.cpp
    validator.cpp
    private/partial_regex.hpp private/partial_regex.cpp
    private/input_mask.hpp private/input_mask.cpp
    controls/text_area.cpp
    controls/text_field.cpp
    theme.cpp
    timer.cpp
    runtime.cpp
    controls/tool_tip.cpp
    scene.cpp
    render_target.cpp
    version.cpp
    window.cpp
    private/window_services.cpp
    private/window_services.hpp

    utils/font_database.cpp
    utils/utf8.cpp
    private/accessible_delegate.hpp
    private/context_access.hpp
    private/gfx.hpp private/gfx.cpp
    private/web_text_input.hpp private/web_text_input.cpp
    private/web_accessibility.hpp private/web_accessibility.cpp
    private/drag_session.hpp private/drag_session.cpp
    private/standard_fonts/standard_fonts.hpp

    ${circle_include_dir}/anchors.hpp
    ${circle_include_dir}/controls/abstract_button.hpp
    ${circle_include_dir}/controls/button.hpp
    ${circle_include_dir}/controls/check_box.hpp
    ${circle_include_dir}/controls/control.hpp
    ${circle_include_dir}/controls/dial.hpp
    ${circle_include_dir}/controls/dialog.hpp
    ${circle_include_dir}/controls/dialog_button_box.hpp
    ${circle_include_dir}/controls/detail/spin_box_control.hpp
    ${circle_include_dir}/controls/detail/text_control.hpp
    ${circle_include_dir}/controls/detail/theme_follower.hpp
    ${circle_include_dir}/controls/double_spin_box.hpp
    ${circle_include_dir}/drag.hpp
    ${circle_include_dir}/drag_handler.hpp
    ${circle_include_dir}/drop_area.hpp
    ${circle_include_dir}/animation_driver.hpp
    ${circle_include_dir}/animation.hpp
    ${circle_include_dir}/animation_group.hpp
    ${circle_include_dir}/sequential_animation.hpp
    ${circle_include_dir}/parallel_animation.hpp
    ${circle_include_dir}/property_action.hpp
    ${circle_include_dir}/behavior.hpp
    ${circle_include_dir}/opengl.hpp
    ${circle_include_dir}/border_image.hpp
    ${circle_include_dir}/application.hpp
    ${circle_include_dir}/color.hpp
    ${circle_include_dir}/column.hpp
    ${circle_include_dir}/controls/combo_box.hpp
    ${circle_include_dir}/declarative.hpp
    ${circle_include_dir}/easing.hpp
    ${circle_include_dir}/embedded_view.hpp
    ${circle_include_dir}/alignment.hpp
    ${circle_include_dir}/orientation.hpp
    ${circle_include_dir}/platform_services.hpp
    ${circle_include_dir}/event.hpp
    ${circle_include_dir}/experimental/markdown_view.hpp
    ${circle_include_dir}/flickable.hpp
    ${circle_include_dir}/font.hpp
    ${circle_include_dir}/number_animation.hpp
    ${circle_include_dir}/color_animation.hpp
    ${circle_include_dir}/interpolator.hpp
    ${circle_include_dir}/property_animation.hpp
    ${circle_include_dir}/transition.hpp
    ${circle_include_dir}/fwd.hpp
    ${circle_include_dir}/gradient.hpp
    ${circle_include_dir}/grid.hpp
    ${circle_include_dir}/grid_layout.hpp
    ${circle_include_dir}/stack_layout.hpp
    ${circle_include_dir}/flow.hpp
    ${circle_include_dir}/focus_scope.hpp
    ${circle_include_dir}/diagnostics.hpp
    ${circle_include_dir}/accessibility.hpp
    ${circle_include_dir}/background_task.hpp
    ${circle_include_dir}/glow.hpp
    ${circle_include_dir}/drop_shadow.hpp
    ${circle_include_dir}/controls/busy_indicator.hpp
    ${circle_include_dir}/controls/frame.hpp
    ${circle_include_dir}/controls/group_box.hpp
    ${circle_include_dir}/controls/pane.hpp
    ${circle_include_dir}/icon.hpp
    ${circle_include_dir}/image.hpp
    ${circle_include_dir}/image_cache.hpp
    ${circle_include_dir}/inner_shadow.hpp
    ${circle_include_dir}/item.hpp
    ${circle_include_dir}/layout.hpp
    ${circle_include_dir}/linear_layout.hpp
    ${circle_include_dir}/row_layout.hpp
    ${circle_include_dir}/column_layout.hpp
    ${circle_include_dir}/item_layer.hpp
    ${circle_include_dir}/shader_effect_source.hpp
    ${circle_include_dir}/shader_effect.hpp
    ${circle_include_dir}/shortcut.hpp
    ${circle_include_dir}/controls/switch_control.hpp
    ${circle_include_dir}/controls/tab_bar.hpp
    ${circle_include_dir}/controls/tab_button.hpp
    ${circle_include_dir}/controls/tool_bar.hpp
    ${circle_include_dir}/controls/tool_button.hpp
    ${circle_include_dir}/controls/tool_separator.hpp
    ${circle_include_dir}/multi_effect.hpp
    ${circle_include_dir}/opacity_mask.hpp
    ${circle_include_dir}/geometry.hpp
    ${circle_include_dir}/texture.hpp
    ${circle_include_dir}/list_model.hpp
    ${circle_include_dir}/grid_view.hpp
    ${circle_include_dir}/item_view.hpp
    ${circle_include_dir}/list_view.hpp
    ${circle_include_dir}/table_model.hpp
    ${circle_include_dir}/table_view.hpp
    ${circle_include_dir}/tree_model.hpp
    ${circle_include_dir}/tree_view.hpp
    ${circle_include_dir}/component.hpp
    ${circle_include_dir}/loader.hpp
    ${circle_include_dir}/mouse_area.hpp
    ${circle_include_dir}/controls/menu.hpp
    ${circle_include_dir}/controls/menu_bar.hpp
    ${circle_include_dir}/controls/menu_bar_item.hpp
    ${circle_include_dir}/controls/menu_item.hpp
    ${circle_include_dir}/controls/menu_separator.hpp
    ${circle_include_dir}/controls/button_group.hpp
    ${circle_include_dir}/controls/container.hpp
    ${circle_include_dir}/repeater.hpp
    ${circle_include_dir}/object.hpp
    ${circle_include_dir}/controls/password_field.hpp
    ${circle_include_dir}/positioner.hpp
    ${circle_include_dir}/controls/progress_bar.hpp
    ${circle_include_dir}/controls/popup.hpp
    ${circle_include_dir}/controls/drawer.hpp
    ${circle_include_dir}/pointer_handler.hpp
    ${circle_include_dir}/tap_handler.hpp
    ${circle_include_dir}/radial_gradient.hpp
    ${circle_include_dir}/conical_gradient.hpp
    ${circle_include_dir}/cursor.hpp
    ${circle_include_dir}/rectangular_glow.hpp
    ${circle_include_dir}/rectangular_shadow.hpp
    ${circle_include_dir}/rectangle.hpp
    ${circle_include_dir}/path_angle_arc.hpp
    ${circle_include_dir}/path_line.hpp
    ${circle_include_dir}/canvas.hpp
    ${circle_include_dir}/file_dialog.hpp
    ${circle_include_dir}/shape.hpp
    ${circle_include_dir}/shape_path.hpp
    ${circle_include_dir}/controls/slider.hpp
    ${circle_include_dir}/controls/spin_box.hpp
    ${circle_include_dir}/controls/stack_view.hpp
    ${circle_include_dir}/row.hpp
    ${circle_include_dir}/controls/radio_button.hpp
    ${circle_include_dir}/controls/scroll_area.hpp
    ${circle_include_dir}/controls/separator.hpp
    ${circle_include_dir}/controls/scroll_bar.hpp
    ${circle_include_dir}/controls/scroll_indicator.hpp
    ${circle_include_dir}/screen.hpp
    ${circle_include_dir}/text.hpp
    ${circle_include_dir}/controls/header_view.hpp
    ${circle_include_dir}/controls/label.hpp
    ${circle_include_dir}/detail/axis_bounds.hpp
    ${circle_include_dir}/detail/text_editor.hpp
    ${circle_include_dir}/detail/velocity_tracker.hpp
    ${circle_include_dir}/text_edit.hpp
    ${circle_include_dir}/text_input.hpp
    ${circle_include_dir}/validator.hpp
    ${circle_include_dir}/controls/text_area.hpp
    ${circle_include_dir}/controls/text_field.hpp
    ${circle_include_dir}/theme.hpp
    ${circle_include_dir}/timer.hpp
    ${circle_include_dir}/controls/tool_tip.hpp
    ${circle_include_dir}/render_target.hpp
    ${circle_include_dir}/runtime.hpp
    ${circle_include_dir}/scene.hpp
    ${circle_include_dir}/sdl_input_adapter.hpp
    ${circle_include_dir}/version.hpp
    ${circle_include_dir}/window.hpp

    ${circle_include_dir}/utils/font_database.hpp
    ${circle_include_dir}/utils/gfx.hpp
    ${circle_include_dir}/utils/utf8.hpp
)

add_library(circle-core ${circle_library_type}
    $<TARGET_OBJECTS:circle-core-objects>
)
target_include_directories(circle-core-objects PRIVATE
    ${circle_SOURCE_DIR}/include
    ${CMAKE_CURRENT_LIST_DIR}
)
# Native builds shape text with SkShaper/HarfBuzz and segment it with ICU
# through SkUnicode; WebAssembly keeps the simple glyph-advance path.
if (TARGET skia::skshaper AND NOT EMSCRIPTEN)
    set(circle_skia_text skia::skshaper)
else()
    set(circle_skia_text)
endif()

# SVG icons need Skia's SVG module, which shapes text with SkShaper, and the
# private headers its public headers include; build_skia.sh installs them.
set(circle_skia_svg)
if (TARGET skia::svg AND circle_skia_text)
    get_target_property(circle_skia_svg_includes skia::svg
        INTERFACE_INCLUDE_DIRECTORIES
    )
    foreach(circle_skia_svg_include IN LISTS circle_skia_svg_includes)
        if (EXISTS "${circle_skia_svg_include}/src/core/SkTHash.h")
            set(circle_skia_svg skia::svg)
        endif()
    endforeach()
endif()

target_link_libraries(circle-core-objects PRIVATE
    circle::reactive SDL3::SDL3-static skia::skia ${circle_skia_svg}
    ${circle_skia_text}
)
if (NOT CIRCLE_BUNDLED_FONTS STREQUAL "none")
    target_sources(circle-core-objects PRIVATE
        private/standard_fonts/Roboto-Bold.ttf.cpp
        private/standard_fonts/Roboto-Regular.ttf.cpp)
    target_compile_definitions(circle-core-objects PRIVATE
        CIRCLE_BUNDLED_UPRIGHT_FONTS)
endif()
if (CIRCLE_BUNDLED_FONTS STREQUAL "all")
    target_sources(circle-core-objects PRIVATE
        private/standard_fonts/Roboto-BoldItalic.ttf.cpp
        private/standard_fonts/Roboto-Italic.ttf.cpp)
    target_compile_definitions(circle-core-objects PRIVATE
        CIRCLE_BUNDLED_ITALIC_FONTS)
endif()

if (circle_skia_text)
    target_compile_definitions(circle-core-objects PRIVATE CIRCLE_TEXT_SHAPING)
endif()
if (circle_skia_svg)
    target_compile_definitions(circle-core-objects PRIVATE CIRCLE_SVG)
endif()
target_compile_definitions(circle-core-objects PRIVATE CIRCLE_BUILDING_LIBRARY)
if (WIN32)
    target_compile_definitions(circle-core-objects PRIVATE
        NOMINMAX WIN32_LEAN_AND_MEAN
    )
endif()
target_compile_options(circle-core-objects PRIVATE
    $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-fno-sanitize=vptr>
)
set_target_properties(circle-core-objects PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
)
if (EMSCRIPTEN)
    target_compile_options(circle-core-objects PRIVATE "-fexceptions")
endif()

if (CIRCLE_TEST OR CIRCLE_BENCHMARKS)
    add_library(circle-test-core STATIC $<TARGET_OBJECTS:circle-core-objects>)
    target_include_directories(circle-test-core PUBLIC ${circle_SOURCE_DIR}/include)
    target_compile_definitions(circle-test-core INTERFACE CIRCLE_STATIC)
    target_link_libraries(circle-test-core PUBLIC
        circle::reactive SDL3::SDL3-static skia::skia
        ${circle_skia_svg} ${circle_skia_text}
    )
endif()

target_include_directories(circle-core PUBLIC
    $<BUILD_INTERFACE:${circle_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_include_directories(circle-core PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

target_compile_features(circle-core PUBLIC
    cxx_std_20
)

target_link_libraries(circle-core
    PUBLIC
        circle::reactive
)

if (EMSCRIPTEN)
    target_link_libraries(circle-core PRIVATE
        $<BUILD_INTERFACE:SDL3::SDL3-static>
        $<BUILD_INTERFACE:skia::skia>
        $<INSTALL_INTERFACE:SDL3::SDL3-static>
        $<INSTALL_INTERFACE:circle::wasm_skia>
    )
else()
    target_link_libraries(circle-core PRIVATE
        $<BUILD_INTERFACE:SDL3::SDL3-static>
        $<BUILD_INTERFACE:skia::skia>
        $<BUILD_INTERFACE:${circle_skia_svg}>
        $<BUILD_INTERFACE:${circle_skia_text}>
    )
endif()

if (NOT EMSCRIPTEN AND NOT ANDROID)
    include(CheckLinkerFlag)
    check_linker_flag(CXX "LINKER:--exclude-libs,ALL"
        CIRCLE_LINKER_SUPPORTS_EXCLUDE_LIBS_ALL
    )
    if (CIRCLE_LINKER_SUPPORTS_EXCLUDE_LIBS_ALL)
        target_link_options(circle-core PRIVATE
            "LINKER:--exclude-libs,ALL"
        )
    endif()
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(${PROJECT_SOURCE_DIR}/cmake/Exports.cmake)
endif()

set_target_properties(circle-core PROPERTIES
    EXPORT_NAME core
    VERSION ${PROJECT_VERSION}
    # No version is binary compatible with another one.
    SOVERSION ${PROJECT_VERSION}
    POSITION_INDEPENDENT_CODE ON
    VISIBILITY_INLINES_HIDDEN YES
)

if (WIN32)
    set_target_properties(circle-core PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS OFF)
endif()

if (EMSCRIPTEN)
    # Circle relies on catching C++ exceptions, which Emscripten disables by
    # default. EXIT_RUNTIME lets application::quit() shut the runtime down
    # (atexit handlers, static destructors, stdio flush) instead of only
    # halting it. SDL's drag-and-drop JavaScript calls _malloc and _free, which
    # optimized builds do not export by default.
    target_compile_options(circle-core PUBLIC "-fexceptions")
    target_link_options(circle-core PUBLIC
        "-fexceptions"
        "-sEXIT_RUNTIME=1"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sSTACK_SIZE=1048576"
        "-sEXPORTED_FUNCTIONS=_main,_malloc,_free"
    )
endif()

add_library(circle::core ALIAS circle-core)

# Skia's Windows ICU reads icudtl.dat from the directory of the executable or
# of the DLL that contains it.
if (WIN32 AND TARGET skia::icu)
    set(circle_icu_data "$<TARGET_FILE_DIR:skia::icu>/icudtl.dat")
    add_custom_target(circle-icu-data
        COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_FILE_DIR:circle-core>"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${circle_icu_data}"
            "$<TARGET_FILE_DIR:circle-core>"
        VERBATIM
    )
    add_dependencies(circle-core circle-icu-data)
    if (TARGET circle-test-core)
        add_dependencies(circle-test-core circle-icu-data)
    endif()
    install(FILES "${circle_icu_data}" DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

# reactive-cpp is part of Circle's public headers, so the package ships the exact
# headers it was built against together with their target.
install(
    TARGETS
        circle-core
        circle-reactive
    EXPORT circleTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

install(
    DIRECTORY "${circle_SOURCE_DIR}/include/circle"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    FILES_MATCHING
    PATTERN "*.hpp"
)

install(
    DIRECTORY "${reactive-cpp_SOURCE_DIR}/include/circle/reactive"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/circle"
)

if (EMSCRIPTEN)
    install(
        FILES "$<TARGET_FILE:skia::skia>"
        DESTINATION "${circle_wasm_skia_install_dir}"
    )
endif()
