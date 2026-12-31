# Installs Circle into an empty prefix, then builds and runs an application that
# knows only that prefix.
file(REMOVE_RECURSE "${WORK_DIR}")
set(prefix "${WORK_DIR}/prefix")

function(run_step name)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result
        OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if (NOT result EQUAL 0)
        message(FATAL_ERROR "${name} failed (${result}):\n${output}")
    endif()
    set(output "${output}" PARENT_SCOPE)
endfunction()

run_step("Install" "${CMAKE_COMMAND}" --install "${CIRCLE_BUILD_DIR}"
    --prefix "${prefix}" --config "${CONFIG}")

set(toolchain)
if (TOOLCHAIN_FILE)
    list(APPEND toolchain "-DCMAKE_TOOLCHAIN_FILE=${TOOLCHAIN_FILE}")
endif()
foreach (variable IN ITEMS CXX_FLAGS EXE_LINKER_FLAGS OSX_ARCHITECTURES
        OSX_DEPLOYMENT_TARGET MSVC_RUNTIME_LIBRARY)
    if (${variable})
        list(APPEND toolchain "-DCMAKE_${variable}=${${variable}}")
    endif()
endforeach()
foreach (source IN ITEMS "${CMAKE_CURRENT_LIST_DIR}" "${STANDALONE_APP}")
    get_filename_component(name "${source}" NAME)
    set(build "${WORK_DIR}/${name}")
    run_step("Configuring ${name}" "${CMAKE_COMMAND}" -S "${source}"
        -B "${build}" -G "${GENERATOR}" "-DCMAKE_CXX_COMPILER=${CXX_COMPILER}"
        "-DCMAKE_BUILD_TYPE=${CONFIG}" "-DCMAKE_PREFIX_PATH=${prefix}"
        ${toolchain})
    run_step("Building ${name}" "${CMAKE_COMMAND}" --build "${build}"
        --config "${CONFIG}")
endforeach()

if (WIN32)
    set(ENV{PATH} "${prefix}/bin;$ENV{PATH}")
endif()
find_program(app installed-app PATHS "${WORK_DIR}/installed-package"
    NO_DEFAULT_PATH REQUIRED)
run_step("Running the application" "${app}")
message(STATUS "${output}")
