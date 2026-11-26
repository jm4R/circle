function(circle_patch_reactive_cpp source_dir)
    if (NOT EXISTS "${source_dir}/include/circle/reactive/ptr.hpp")
        message(FATAL_ERROR "The reactive-cpp source directory is required for Circle's pointer lifetime patch")
    endif()
    find_package(Git REQUIRED QUIET)
    set(patch_file "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/patches/reactive-cpp-ptr-move.patch")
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
        message(FATAL_ERROR "Update the reactive-cpp pointer lifetime patch for this dependency revision: ${patch_error}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" apply "${patch_file}"
        WORKING_DIRECTORY "${source_dir}"
        COMMAND_ERROR_IS_FATAL ANY
    )
    message(STATUS "Applied reactive-cpp pointer lifetime patch")
endfunction()
