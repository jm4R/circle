set(circle_include_dir ${circle_SOURCE_DIR}/include/circle)

add_library(circle-core STATIC
    anchors.cpp
    animation_driver.cpp
    behavior.cpp
    abstract_button.cpp
    button.cpp
    check_box.cpp
    control.cpp
    dialog.cpp
    double_spin_box.cpp
    drag_handler.cpp
    application.cpp
    color.cpp
    column.cpp
    combo_box.cpp
    number_animation.cpp
    event.cpp
    font.cpp
    gradient.cpp
    grid.cpp
    flow.cpp
    glow.cpp
    group_box.cpp
    image.cpp
    inner_shadow.cpp
    item.cpp
    layout.cpp
    linear_layout.cpp
    item_layer.cpp
    shader_effect_source.cpp
    shortcut.cpp
    switch_control.cpp
    tab_bar.cpp
    tab_button.cpp
    multi_effect.cpp
    private/effect_source_proxy.cpp
    private/control_paint.cpp
    private/spin_box_control.cpp
    private/source_layer.cpp
    private/render_device.cpp
    private/texture_backend.hpp
    texture.cpp
    list_view.cpp
    mouse_area.cpp
    menu.cpp
    menu_item.cpp
    object.cpp
    password_field.cpp
    positioner.cpp
    progress_bar.cpp
    popup.cpp
    pointer_handler.cpp
    tap_handler.cpp
    rectangular_glow.cpp
    rectangular_shadow.cpp
    rectangle.cpp
    shape.cpp
    shape_path.cpp
    slider.cpp
    spin_box.cpp
    stack_view.cpp
    row.cpp
    radio_button.cpp
    flickable.cpp
    scroll_bar.cpp
    scroll_indicator.cpp
    screen.cpp
    scroll_area.cpp
    separator.cpp
    text.cpp
    label.cpp
    text_edit.cpp
    text_field.cpp
    theme.cpp
    timer.cpp
    tool_tip.cpp
    window.cpp

    utils/font_database.cpp
    utils/utf8.cpp
    private/gfx.hpp private/gfx.cpp
    private/standard_fonts/Roboto-Bold.ttf.cpp
    private/standard_fonts/Roboto-BoldItalic.ttf.cpp
    private/standard_fonts/Roboto-Italic.ttf.cpp
    private/standard_fonts/Roboto-Regular.ttf.cpp
    private/standard_fonts/standard_fonts.hpp

    ${circle_include_dir}/anchors.hpp
    ${circle_include_dir}/abstract_button.hpp
    ${circle_include_dir}/button.hpp
    ${circle_include_dir}/check_box.hpp
    ${circle_include_dir}/control.hpp
    ${circle_include_dir}/dialog.hpp
    ${circle_include_dir}/detail/spin_box_control.hpp
    ${circle_include_dir}/double_spin_box.hpp
    ${circle_include_dir}/drag_handler.hpp
    ${circle_include_dir}/animation_driver.hpp
    ${circle_include_dir}/behavior.hpp
    ${circle_include_dir}/application.hpp
    ${circle_include_dir}/color.hpp
    ${circle_include_dir}/column.hpp
    ${circle_include_dir}/combo_box.hpp
    ${circle_include_dir}/declarative.hpp
    ${circle_include_dir}/easing.hpp
    ${circle_include_dir}/event.hpp
    ${circle_include_dir}/flickable.hpp
    ${circle_include_dir}/font.hpp
    ${circle_include_dir}/number_animation.hpp
    ${circle_include_dir}/fwd.hpp
    ${circle_include_dir}/gradient.hpp
    ${circle_include_dir}/grid.hpp
    ${circle_include_dir}/flow.hpp
    ${circle_include_dir}/glow.hpp
    ${circle_include_dir}/group_box.hpp
    ${circle_include_dir}/image.hpp
    ${circle_include_dir}/inner_shadow.hpp
    ${circle_include_dir}/item.hpp
    ${circle_include_dir}/layout.hpp
    ${circle_include_dir}/linear_layout.hpp
    ${circle_include_dir}/row_layout.hpp
    ${circle_include_dir}/column_layout.hpp
    ${circle_include_dir}/item_layer.hpp
    ${circle_include_dir}/shader_effect_source.hpp
    ${circle_include_dir}/shortcut.hpp
    ${circle_include_dir}/switch_control.hpp
    ${circle_include_dir}/tab_bar.hpp
    ${circle_include_dir}/tab_button.hpp
    ${circle_include_dir}/multi_effect.hpp
    ${circle_include_dir}/geometry.hpp
    ${circle_include_dir}/texture.hpp
    ${circle_include_dir}/list_model.hpp
    ${circle_include_dir}/list_view.hpp
    ${circle_include_dir}/mouse_area.hpp
    ${circle_include_dir}/menu.hpp
    ${circle_include_dir}/menu_item.hpp
    ${circle_include_dir}/repeater.hpp
    ${circle_include_dir}/object.hpp
    ${circle_include_dir}/password_field.hpp
    ${circle_include_dir}/positioner.hpp
    ${circle_include_dir}/progress_bar.hpp
    ${circle_include_dir}/popup.hpp
    ${circle_include_dir}/pointer_handler.hpp
    ${circle_include_dir}/tap_handler.hpp
    ${circle_include_dir}/rectangular_glow.hpp
    ${circle_include_dir}/rectangular_shadow.hpp
    ${circle_include_dir}/rectangle.hpp
    ${circle_include_dir}/path_angle_arc.hpp
    ${circle_include_dir}/path_line.hpp
    ${circle_include_dir}/shape.hpp
    ${circle_include_dir}/shape_path.hpp
    ${circle_include_dir}/slider.hpp
    ${circle_include_dir}/spin_box.hpp
    ${circle_include_dir}/stack_view.hpp
    ${circle_include_dir}/row.hpp
    ${circle_include_dir}/radio_button.hpp
    ${circle_include_dir}/scroll_area.hpp
    ${circle_include_dir}/separator.hpp
    ${circle_include_dir}/scroll_bar.hpp
    ${circle_include_dir}/scroll_indicator.hpp
    ${circle_include_dir}/screen.hpp
    ${circle_include_dir}/text.hpp
    ${circle_include_dir}/label.hpp
    ${circle_include_dir}/text_edit.hpp
    ${circle_include_dir}/text_field.hpp
    ${circle_include_dir}/theme.hpp
    ${circle_include_dir}/timer.hpp
    ${circle_include_dir}/tool_tip.hpp
    ${circle_include_dir}/window.hpp

    ${circle_include_dir}/utils/font_database.hpp
    ${circle_include_dir}/utils/gfx.hpp
    ${circle_include_dir}/utils/utf8.hpp
)

target_include_directories(circle-core SYSTEM PUBLIC
    ${circle_SOURCE_DIR}/include
)

target_include_directories(circle-core PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
)

target_compile_features(circle-core PUBLIC
    cxx_std_17
)

target_link_libraries(circle-core PUBLIC
    circle::reactive
    SDL3::SDL3
    skia::skia
)

if (EMSCRIPTEN)
    target_link_options(circle-core PUBLIC "-sASYNCIFY")
endif()

add_library(circle::core ALIAS circle-core)
