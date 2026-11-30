function(circle_apply_reactive_cpp_patch source_dir patch_name)
    set(patch_file "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/patches/${patch_name}.patch")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch_file}")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${patch_file}"
        WORKING_DIRECTORY "${source_dir}"
        RESULT_VARIABLE already_applied
        OUTPUT_QUIET ERROR_QUIET
    )
    if (already_applied EQUAL 0)
        return()
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" apply --check "${patch_file}"
        WORKING_DIRECTORY "${source_dir}"
        RESULT_VARIABLE applicable
        OUTPUT_QUIET ERROR_VARIABLE patch_error
    )
    if (NOT applicable EQUAL 0)
        message(FATAL_ERROR "Update ${patch_name}.patch for this reactive-cpp revision: ${patch_error}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" apply "${patch_file}"
        WORKING_DIRECTORY "${source_dir}"
        COMMAND_ERROR_IS_FATAL ANY
    )
    message(STATUS "Applied ${patch_name}.patch")
endfunction()

function(circle_patch_reactive_cpp source_dir)
    if (NOT EXISTS "${source_dir}/include/circle/reactive/ptr.hpp")
        message(FATAL_ERROR "The reactive-cpp source directory is required for Circle's dependency patches")
    endif()
    find_package(Git REQUIRED QUIET)
    circle_apply_reactive_cpp_patch("${source_dir}" reactive-cpp-ptr-move)
    circle_apply_reactive_cpp_patch("${source_dir}" reactive-cpp-set-current-value)
endfunction()
